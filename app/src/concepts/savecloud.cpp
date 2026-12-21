// PS5 SaveCloud - controller-first backup and post-format recovery application.
// Copyright (C) 2026 PS5 SaveCloud contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "concepts/concepts.hpp"
#include "core/save_file.hpp"
#include "garlic/savecloud.hpp"
#include "garlic/worker.hpp"
#include "platform/ps5/system.hpp"
#include "ui/components.hpp"
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace hui::concepts
{
namespace
{
namespace j = garlic::json;
namespace sc = garlic::savecloud;
enum class Page
{
    home,
    backups,
    versions,
    sources,
    source_profile,
    target_profile,
    review,
    devices,
    drive
};
enum class Task
{
    none,
    startup,
    sources,
    settings,
    status,
    local,
    cloud,
    prepare,
    users,
    validate,
    commit,
    confirm_point,
    online,
    devices,
    configure,
    auth_start,
    auth_poll,
    save_settings,
    backup
};
std::string str(const j::Value &v, const char *key)
{
    std::string s;
    j::string(v, key, &s);
    return s;
}
bool flag(const j::Value &v, const char *key)
{
    bool b = false;
    j::boolean(v, key, &b);
    return b;
}
ui::ListItem row(std::string title, std::string subtitle = {})
{
    ui::ListItem item;
    item.title = std::move(title);
    item.subtitle = std::move(subtitle);
    item.chevron = true;
    return item;
}
constexpr app::TourStep kTour[] = {
    {4.0f, 0, Direction::none, "home"},
    {0.4f, action_bit(Action::confirm)},
    {0.5f, 0, Direction::none, "recovery"},
    {0.3f, action_bit(Action::confirm)},
    {0.5f, 0, Direction::none, "versions"},
    {0.3f, action_bit(Action::confirm)},
    {4.0f, 0, Direction::none, "recovery-point"},
    {0.4f, action_bit(Action::back)},
    {0.4f, 0, Direction::down},
    {0.4f, 0, Direction::down},
    {0.4f, action_bit(Action::confirm)},
    {0.5f, 0, Direction::none, "google-drive"},
    {0.4f, action_bit(Action::back)},
};
class SaveCloud final : public app::Concept
{
    app::Context &context_;
    garlic::Worker worker_;
    ui::ListView list_;
    ui::Dialog dialog_;
    Page page_ = Page::home;
    Task task_ = Task::none;
    float clock_ = 0, poll_ = 0;
    bool drive_busy_ = false;
    bool ready_ = false, drive_enabled_ = false, authorized_ = false, external_enabled_ = false,
         automatic_ = false;
    bool validated_ = false, confirm_restore_ = false;
    std::string message_ = "Iniciando serviço de backup...", error_, external_path_, auth_code_,
                auth_url_;
    std::string token_, source_uid_, target_uid_, target_title_, plan_, next_page_,
        online_identity_;
    std::vector<sc::Backup> backups_, listed_backups_, versions_;
    sc::Backup selected_;
    std::vector<garlic::User> users_;
    std::vector<std::string> profiles_, device_roots_, source_ids_, source_names_;

  public:
    explicit SaveCloud(app::Context &context) : context_(context)
    {
        list_.style.theme = ui::themes().front();
        list_.style.theme.accent = gfx::Color::rgb(0x67e8c0);
        list_.style.title_size = 28;
        list_.style.subtitle_size = 23;
        list_.style.row_height = 94;
        list_.style.cards = true;
        list_.set_bounds({96, 250, 1070, 650});
        dialog_.style.theme = list_.style.theme;
        dialog_.style.width = 1000;
        list_.style.reduced_motion = context_.settings.reduced_motion;
        dialog_.style.reduced_motion = context_.settings.reduced_motion;
    }
    const app::ConceptInfo &info() const override
    {
        static constexpr const char *techniques[] = {"Backup externo", "Recuperação por perfil",
                                                     "Google Drive"};
        static const app::ConceptInfo value{"savecloud",
                                            "PS5 SaveCloud",
                                            "Seus saves, prontos para voltar",
                                            "src/concepts/savecloud.cpp",
                                            audio::SoundSet::glass,
                                            gfx::Color::rgb(0x67e8c0),
                                            techniques};
        return value;
    }
    void enter() override
    {
#if defined(__linux__)
        ready_ = true;
        message_ = "Prévia no PC — nenhuma operação no console";
        backups_ = {
            {"PPSA99310",
             "20240101-120000_PPSA99310_confirmed.zip",
             "/mnt/usb1/PS5-SaveCloud/backups/PPSA99310/all/"
             "20240101-120000_PPSA99310_confirmed.zip",
             {},
             "external"},
            { "PPSA99199",
              "20240101-110000_PPSA99199_all_enc.zip",
              "/mnt/usb1/PS5-SaveCloud/backups/PPSA99199/all/20240101-110000_PPSA99199_all_enc.zip",
              {},
              "external" }};
        home();
#else
        task_ = Task::startup;
        worker_.start(garlic::Job{garlic::JobType::startup});
        home();
#endif
    }
    void shutdown() override
    {
        worker_.stop();
    }
    std::span<const app::TourStep> tour() const override
    {
        return kTour;
    }
    void update(const InputFrame &input, float dt, app::Feedback &feedback) override
    {
        clock_ += dt;
        poll_ += dt;
        garlic::Result result;
        if (worker_.try_result(&result))
            receive(result);
        if (dialog_.is_open())
        {
            const auto event = dialog_.handle(input, feedback);
            if (event == ui::Event::activated && dialog_.choice() == 1 && confirm_restore_)
            {
                confirm_restore_ = false;
                request(Task::commit, "/api/savecloud/restore/commit", parameters());
            }
        }
        else if (task_ == Task::none)
        {
            const auto event = list_.handle(input, feedback);
            if (event == ui::Event::cancelled)
            {
                auth_code_.clear();
                home();
            }
            if (event == ui::Event::activated)
                activate(list_.focus(), feedback);
            if (page_ == Page::drive && !auth_code_.empty() && poll_ > 5)
            {
                poll_ = 0;
                request(Task::auth_poll, "/api/savecloud/drive/poll", "{}");
            }
        }
        list_.update(dt);
        dialog_.update(dt);
    }
    void draw(app::Frame &frame) const override
    {
        frame.backdrop.mode = gfx::BackdropMode::gradient;
        for (auto &c : frame.backdrop.colors)
            c = gfx::Color::rgb(0x101e31);
        const auto ink = gfx::Color::rgb(0xf1f8fc), muted = gfx::Color::rgb(0xb1c6d7),
                   mint = gfx::Color::rgb(0x67e8c0);
        ui::text(frame.scene, context_.fonts.display, "PS5 SaveCloud 0.5", 96, 124, 52, ink);
        ui::text(frame.scene, context_.fonts.regular,
                 "Backup e recuperação de jogos, ports e recomps", 98, 173, 25, muted);
        ui::Canvas canvas{frame.scene, context_.fonts, frame.glass_texture, clock_};
        list_.draw(canvas);
        ui::text(frame.scene, context_.fonts.semibold, "SEU PROGRESSO CONTINUA", 1230, 289, 24,
                 mint);
        std::string explanation =
            "Após reinstalar o aplicativo, conecte o disco externo ou autorize novamente o Google "
            "Drive. Escolha o jogo, o perfil e revise a restauração.";
        if (page_ == Page::review)
            explanation = plan_;
        if (page_ == Page::versions)
            explanation =
                "Escolha o ponto protegido ou uma versão anterior do progresso. O histórico reúne "
                "as edições do mesmo jogo. Um backup novo não apaga os anteriores.";
        if (page_ == Page::drive)
            explanation = auth_code_.empty()
                              ? "A conta do Drive precisa de nova autorização depois de formatar o "
                                "PS5. Nenhum login na PSN é usado. A credencial atual está em "
                                "teste: a autorização do Google pode expirar em 7 dias."
                              : "No celular, abra:\n" + auth_url_ + "\n\nCódigo: " + auth_code_ +
                                    "\n\nAguardando sua autorização...";
        ui::paragraph(frame.scene, context_.fonts.regular, explanation, 1230, 345, 27, 560, 39, ink,
                      14);
        const std::string status =
            task_ != Task::none ? "Aguarde: " + message_ : (!error_.empty() ? error_ : message_);
        ui::paragraph(frame.scene, context_.fonts.regular, status, 98, 943, 23, 1720, 32,
                      !error_.empty() ? gfx::Color::rgb(0xffbdaf) : muted, 2);
        ui::text(frame.scene, context_.fonts.regular, "X  Selecionar       O  Voltar", 98, 1030, 23,
                 muted);
        frame.glass = dialog_.visible();
        ui::Canvas overlay{frame.overlay, context_.fonts, frame.glass_texture, clock_};
        dialog_.draw(overlay);
    }

  private:
    void items(std::vector<ui::ListItem> rows)
    {
        list_.set_items(std::move(rows));
        list_.set_focus(0, true);
    }
    void home()
    {
        page_ = Page::home;
        confirm_restore_ = false;
        items({row("Recuperar últimos saves", "Disco externo, console e Google Drive"),
               row("Criar backup agora", "Escolher um jogo com o jogo fechado"),
               row("Google Drive",
                   authorized_ ? "Conta autorizada" : "Conectar ou renovar autorização"),
               row("Backup automático e disco externo",
                   automatic_ ? "Ativado ao fechar o jogo" : "Configurar proteção do progresso"),
               row("Atualizar catálogo", "Buscar novamente os backups disponíveis"),
               row("Sair", "O serviço de backup continua em segundo plano")});
    }
    void request(Task task, std::string path, std::string body = {})
    {
#if defined(__linux__)
        if (task == Task::prepare)
        {
            token_ = "host-preview-only";
            source_uid_ = target_uid_ = "12345678";
            target_title_ = selected_.title;
            error_.clear();
            review();
            return;
        }
        (void)path;
        (void)body;
        error_ = "Prévia: esta ação exige o aplicativo instalado no PS5.";
#else
        garlic::Job job{garlic::JobType::savecloud_request};
        job.request_path = std::move(path);
        job.request_body = std::move(body);
        if (worker_.start(job))
        {
            task_ = task;
            error_.clear();
            message_ = "Processando solicitação";
        }
#endif
    }
    void show_backups()
    {
        page_ = Page::backups;
        listed_backups_ = sc::latest(backups_);
        std::vector<ui::ListItem> rows;
        for (const auto &b : listed_backups_)
            rows.push_back(row(b.game_name.empty() ? sc::display_title(b.title) : b.game_name,
                               (sc::protected_point(b) ? "Protegido · " : "Não confirmado · ") +
                                   b.name.substr(0, 15) + " · " +
                                   (b.location == "external" ? "Disco externo" : b.location)));
        if (rows.empty())
        {
            auto empty =
                row("Nenhum backup encontrado", "Conecte o disco externo ou autorize o Drive");
            empty.disabled = true;
            rows.push_back(empty);
        }
        items(std::move(rows));
    }
    void show_versions(const sc::Backup &game)
    {
        page_ = Page::versions;
        versions_ = sc::versions(backups_, game);
        std::vector<ui::ListItem> rows;
        for (const auto &b : versions_)
            rows.push_back(
                row((sc::protected_point(b) ? "Protegido · " : "Backup · ") + b.name.substr(0, 15),
                    b.title + (b.version.empty() ? "" : " · versão " + b.version) + " · " +
                        (b.location == "external" ? "Disco externo" : b.location)));
        items(std::move(rows));
    }
    std::string parameters() const
    {
        return "{\"token\":" + sc::quote(token_) + ",\"source_uid\":" + sc::quote(source_uid_) +
               ",\"target_uid\":" + sc::quote(target_uid_) +
               ",\"target_title\":" + sc::quote(target_title_) + "}";
    }
    void review()
    {
        page_ = Page::review;
        validated_ = false;
        plan_ =
            "Jogo: " +
            (selected_.game_name.empty() ? sc::display_title(selected_.title)
                                         : selected_.game_name) +
            "\nBackup: " + selected_.name +
            "\nPerfil de origem: " + (source_uid_.empty() ? "Save do port" : source_uid_) +
            "\nPerfil no PS5: " + target_uid_ + "\nEdição de destino: " + target_title_ +
            (selected_.version.empty() ? "" : "\nVersão do backup: " + selected_.version) +
            (sc::protected_point(selected_)
                 ? "\nPonto protegido: novos saves não o substituem."
                 : "\nBackup não confirmado: proteja o progresso desejado antes de restaurar.") +
            "\n\nO jogo deve estar fechado. Saves nativos podem exigir a mesma conta e um save "
            "inicial criado no jogo.";
        items({row("Verificar compatibilidade", "Valida o backup sem substituir os saves"),
               row("Restaurar este save", "Disponível depois da verificação"),
               row("Proteger este backup", "Confirmo que este é o progresso que quero preservar"),
               row("Conferir fontes online", "Consulta códigos e edições em catálogos públicos"),
               row("Cancelar", "Voltar ao início")});
    }
    void activate(int index, app::Feedback &feedback)
    {
        if (index < 0)
            return;
        const auto i = static_cast<std::size_t>(index);
        if (page_ == Page::home)
        {
            if (index == 0)
                show_backups();
            else if (index == 1)
            {
                page_ = Page::sources;
                std::vector<ui::ListItem> rows;
                for (const auto &name : source_names_)
                    rows.push_back(row(name));
                items(std::move(rows));
            }
            else if (index == 2)
            {
                page_ = Page::drive;
                items(
                    {row("Autorizar Google Drive", "Abra o código no navegador do celular"),
                     row("Atualizar backups do Drive", "Consultar arquivos da conta autorizada")});
            }
            else if (index == 3)
                request(Task::devices, "/api/savecloud/devices");
            else if (index == 4)
            {
                ready_ = false;
                request(Task::sources, "/api/savecloud/sources");
            }
            else if (index == 5)
            {
#if !defined(__linux__)
                sys::quit();
#endif
            }
        }
        else if (page_ == Page::backups && i < listed_backups_.size())
            show_versions(listed_backups_[i]);
        else if (page_ == Page::versions && i < versions_.size())
        {
            selected_ = versions_[i];
            request(Task::prepare, "/api/savecloud/restore/prepare",
                    selected_.drive_id.empty()
                        ? "{\"path\":" + sc::quote(selected_.path) + "}"
                        : "{\"drive_id\":" + sc::quote(selected_.drive_id) + "}");
        }
        else if (page_ == Page::source_profile && i < profiles_.size())
        {
            source_uid_ = profiles_[i];
            request(Task::users, "/api/users");
        }
        else if (page_ == Page::target_profile && i < users_.size())
        {
            target_uid_ = users_[i].id;
            review();
        }
        else if (page_ == Page::review)
        {
            if (index == 0)
                request(Task::validate, "/api/savecloud/restore/validate_native", parameters());
            else if (index == 1 && validated_)
            {
                confirm_restore_ = true;
                ui::DialogContent content;
                content.icon = ui::StatusKind::warning;
                content.title = "Restaurar o progresso deste jogo?";
                content.body = "O save atual será substituído pelo backup selecionado. O "
                               "aplicativo preserva uma cópia anterior quando há dados existentes. "
                               "Mantenha o jogo fechado e não desligue o PS5.";
                content.buttons = {{"Cancelar"}, {"Restaurar", ui::ButtonKind::primary, true}};
                dialog_.open(content, feedback);
            }
            else if (index == 2)
            {
                auto body = parameters();
                body.pop_back();
                body += ",\"confirm_progress\":true}";
                request(Task::confirm_point, "/api/savecloud/restore/confirm_point",
                        std::move(body));
            }
            else if (index == 3)
                request(Task::online, "/api/savecloud/restore/check_online", parameters());
            else if (index == 4)
                home();
            else
                error_ = "Verifique a compatibilidade antes de restaurar.";
        }
        else if (page_ == Page::sources && i < source_ids_.size())
            request(Task::backup, "/api/cloud/upload_title?id=" +
                                      garlic::percent_encode(source_ids_[i]) + "&mode=enc");
        else if (page_ == Page::devices && i < device_roots_.size())
        {
            external_path_ =
                device_roots_[i].empty() ? "" : device_roots_[i] + "/PS5-SaveCloud/backups";
            request(Task::save_settings, "/api/savecloud/settings",
                    "{\"auto_backup\":true,\"external_enabled\":" +
                        std::string(external_path_.empty() ? "false" : "true") +
                        ",\"drive_enabled\":" + std::string(authorized_ ? "true" : "false") +
                        ",\"external_path\":" + sc::quote(external_path_) + "}");
        }
        else if (page_ == Page::drive)
        {
            if (index == 1)
            {
                next_page_.clear();
                request(Task::cloud, "/api/savecloud/drive/backups");
            }
            else
            {
                request(Task::auth_start, "/api/savecloud/drive/start", "{}");
            }
        }
    }
    void receive(const garlic::Result &result)
    {
        const auto previous = task_;
        task_ = Task::none;
        if (!result.error.empty())
        {
            if (previous == Task::auth_poll)
                auth_code_.clear();
            error_ = result.error;
            return;
        }
        if (previous == Task::startup)
        {
            users_ = result.users;
            ready_ = true;
            request(Task::sources, "/api/savecloud/sources");
            return;
        }
        auto doc = j::parse(result.response_body);
        if (!doc.error.empty())
        {
            error_ = "Resposta inválida do serviço: " + doc.error;
            return;
        }
        if (j::has_error(doc.root, &error_))
        {
            if (previous == Task::auth_poll)
                auth_code_.clear();
            return;
        }
        const auto &v = doc.root;
        if (previous == Task::sources)
        {
            source_ids_.clear();
            source_names_.clear();
            if (const auto *a = j::array(v, "sources"))
                for (const auto &s : a->elements)
                    if (flag(s, "available") && std::find(source_ids_.begin(), source_ids_.end(),
                                                          str(s, "id")) == source_ids_.end())
                    {
                        source_ids_.push_back(str(s, "id"));
                        source_names_.push_back(str(s, "name"));
                    }
            request(Task::settings, "/api/savecloud/settings");
        }
        else if (previous == Task::settings)
        {
            automatic_ = flag(v, "auto_backup");
            external_enabled_ = flag(v, "external_enabled");
            drive_enabled_ = flag(v, "drive_enabled");
            external_path_ = str(v, "external_path");
            request(Task::status, "/api/savecloud/drive/status");
        }
        else if (previous == Task::status)
        {
            authorized_ = flag(v, "authorized");
            drive_busy_ = flag(v, "busy");
            request(Task::local, "/api/savecloud/backups");
        }
        else if (previous == Task::local)
        {
            backups_ = sc::parse_backups(v, false);
            if (authorized_ && !drive_busy_)
                request(Task::cloud, "/api/savecloud/drive/backups");
            else
            {
                message_ = drive_busy_ ? "Drive ocupado. Exibindo cópias locais. Atualize após o envio."
                                       : "Catálogo atualizado. Backups no disco externo funcionam sem internet.";
                ready_ = true;
                home();
            }
        }
        else if (previous == Task::cloud)
        {
            auto found = sc::parse_backups(v, true);
            backups_.insert(backups_.end(), found.begin(), found.end());
            next_page_ = str(v, "nextPageToken");
            if (!next_page_.empty())
                request(Task::cloud, "/api/savecloud/drive/backups?page_token=" +
                                         garlic::percent_encode(next_page_));
            else
            {
                ready_ = true;
                message_ = "Backups do disco e do Drive consultados.";
                backups_ = sc::latest(std::move(backups_));
                if (page_ == Page::drive)
                    show_backups();
                else
                    home();
            }
        }
        else if (previous == Task::prepare)
        {
            online_identity_ = str(v, "online_identity");
            target_title_ = str(v, "target_title");
            if (target_title_.empty())
                target_title_ = selected_.title;
            token_ = str(v, "token");
            if (token_.empty())
            {
                error_ = "O serviço não forneceu um plano de recuperação válido.";
                return;
            }
            profiles_.clear();
            source_uid_.clear();
            if (const auto *a = j::array(v, "profiles"))
                for (const auto &p : a->elements)
                    profiles_.push_back(p.text);
            if (profiles_.size() > 1)
            {
                page_ = Page::source_profile;
                std::vector<ui::ListItem> rows;
                for (const auto &p : profiles_)
                    rows.push_back(row("Perfil do backup: " + p));
                items(std::move(rows));
            }
            else
            {
                if (!profiles_.empty())
                    source_uid_ = profiles_[0];
                request(Task::users, "/api/users");
            }
        }
        else if (previous == Task::users)
        {
            if (!garlic::parse_users(result.response_body, &users_, &error_))
                return;
            page_ = Page::target_profile;
            std::vector<ui::ListItem> rows;
            for (const auto &user : users_)
                rows.push_back(row(user.name, "Restaurar neste perfil: " + user.id));
            if (rows.empty())
            {
                error_ = "Crie um perfil local no PS5 antes de restaurar.";
                home();
            }
            else
                items(std::move(rows));
        }
        else if (previous == Task::validate)
        {
            validated_ = flag(v, "ok");
            message_ = "Verificação concluída; saves instalados preservados. Revise e confirme "
                       "para restaurar.";
        }
        else if (previous == Task::commit)
        {
            message_ = "Restauração concluída. Abra o jogo e confira seu progresso.";
            home();
        }
        else if (previous == Task::confirm_point)
        {
            message_ = "Ponto protegido no console. Drive: " +
                       std::string(flag(v, "drive_verified") ? "verificado" : "não confirmado") +
                       ". Disco externo: " +
                       std::string(flag(v, "external_verified") ? "verificado" : "não confirmado") +
                       ". Atualize a lista para restaurar o ponto protegido.";
            home();
        }
        else if (previous == Task::online)
        {
            online_identity_ = str(v, "catalog_identity_status");
            message_ = "Catálogos: " + online_identity_ +
                       ". O formato do save ainda precisa ser verificado.";
        }
        else if (previous == Task::devices)
        {
            page_ = Page::devices;
            device_roots_ = {""};
            std::vector<ui::ListItem> rows = {
                row("Ativar sem disco externo", "Cópia local e Google Drive, se autorizado")};
            if (const auto *a = j::array(v, "devices"))
                for (const auto &d : a->elements)
                {
                    device_roots_.push_back(str(d, "root"));
                    char capacity[160];
                    const auto *total = d.member("bytes"), *free = d.member("free");
                    std::snprintf(capacity, sizeof capacity, "%.0f GiB · %.0f GiB livres%s",
                                  total ? total->number / 1073741824.0 : 0,
                                  free ? free->number / 1073741824.0 : 0,
                                  flag(d, "has_savecloud") ? " · Backups reconhecidos" : "");
                    rows.push_back(row("Usar " + str(d, "root"), capacity));
                }
            if (rows.empty())
            {
                error_ = "Conecte um disco externo gravável e tente novamente.";
                home();
            }
            else
                items(std::move(rows));
        }
        else if (previous == Task::configure)
            request(Task::auth_start, "/api/savecloud/drive/start", "{}");
        else if (previous == Task::auth_start)
        {
            auth_code_ = str(v, "user_code");
            auth_url_ = str(v, "verification_url");
            if (auth_url_.empty())
                auth_url_ = str(v, "verification_uri");
            poll_ = 0;
            message_ = "Autorize a conta no celular; não feche esta tela.";
        }
        else if (previous == Task::auth_poll)
        {
            if (str(v, "state") == "connected")
            {
                authorized_ = true;
                automatic_ = true;
                auth_code_.clear();
                request(Task::save_settings, "/api/savecloud/settings",
                        "{\"auto_backup\":" + std::string(automatic_ ? "true" : "false") +
                            ",\"external_enabled\":" +
                            std::string(external_enabled_ ? "true" : "false") +
                            ",\"drive_enabled\":true,\"external_path\":" +
                            sc::quote(external_path_) + "}");
            }
        }
        else if (previous == Task::save_settings)
        {
            message_ = "Configuração salva. O backup automático precisa concluir antes de desligar "
                       "o console.";
            request(Task::sources, "/api/savecloud/sources");
        }
        else if (previous == Task::backup)
        {
            message_ =
                "Backup solicitado. Aguarde a conclusão pelo serviço antes de desligar o console.";
            home();
        }
    }
};
} // namespace
std::unique_ptr<app::Concept> make_savecloud(app::Context &context)
{
    return std::make_unique<SaveCloud>(context);
}
} // namespace hui::concepts
