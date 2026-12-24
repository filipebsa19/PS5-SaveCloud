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
#include <cstdlib>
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
    options,
    phone,
    backups,
    versions,
    actions,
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
    phone,
    prepare,
    users,
    validate,
    commit,
    devices,
    configure,
    auth_start,
    auth_poll,
    save_settings,
    trash,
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
    {0.3f, action_bit(Action::menu)},
    {0.6f, 0, Direction::none, "delete-game"},
    {0.4f, action_bit(Action::back)},
    {0.4f, 0, Direction::none, "cancel-game"},
    {0.3f, action_bit(Action::confirm)},
    {0.5f, 0, Direction::none, "versions"},
    {0.3f, action_bit(Action::menu)},
    {0.3f, action_bit(Action::confirm)},
    {0.3f, 0, Direction::down},
    {0.3f, action_bit(Action::confirm)},
    {0.5f, 0, Direction::none, "multi"},
    {0.3f, action_bit(Action::west)},
    {0.3f, action_bit(Action::confirm)},
    {0.5f, 0, Direction::none, "locations"},
    {0.3f, action_bit(Action::back)},
    {0.3f, action_bit(Action::north)},
    {0.5f, 0, Direction::none, "review-multi"},
    {0.3f, action_bit(Action::back)},
    {0.3f, action_bit(Action::back)},
    {0.3f, 0, Direction::up},
    {0.3f, 0, Direction::down},
    {0.3f, action_bit(Action::confirm)},
    {0.5f, 0, Direction::none, "details"},
    {0.3f, action_bit(Action::page_next)},
    {0.3f, 0, Direction::down},
    {0.3f, action_bit(Action::confirm)},
    {0.4f, 0, Direction::none, "marked"},
    {0.3f, action_bit(Action::north)},
    {0.5f, 0, Direction::none, "cleanup"},
    {0.3f, action_bit(Action::back)},
    {0.3f, action_bit(Action::back)},
    {0.3f, action_bit(Action::back)},
    {0.3f, action_bit(Action::back)},
    {0.3f, action_bit(Action::back)},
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
    std::uint32_t texture_=0;
    float delay_=0,aspect_=1;
    int slot_=0,total_=0;
    bool waiting_=false,wanted_=false;
    std::string art_key_,notes_,caption_;
    bool deleting_ = false, dismissed_ = false;
    float elapsed_ = 0;
    float clock_ = 0, poll_ = 0;
    bool connected_=false,only_drive_=false,checking_=false,complete_=false;
    unsigned generation_=0,pages_=0;
    bool drive_busy_ = false;
    float qr_due_=0,qr_age_=0;
    bool qr_pending_=false;
    unsigned qr_generation_=0;
    std::string phone_mode_,phone_rights_,phone_url_,phone_bits_,phone_pin_,phone_user_,fingerprint_;
    bool ready_ = false, drive_enabled_ = false, authorized_ = false, external_enabled_ = false,
         automatic_ = false;
    std::vector<sc::Backup> origins_,source_catalog_;
    bool validated_ = false, confirm_restore_ = false;
    std::string message_ = "Iniciando serviço de backup...", error_, external_path_, auth_code_,
                auth_url_;
    std::string token_, source_uid_, target_uid_, target_title_, plan_, next_page_,
        online_identity_;
    std::vector<sc::Backup> backups_, listed_backups_, versions_;
    sc::Backup selected_;
    std::vector<sc::Backup> picked_;
    int history_focus_=0;
    std::size_t done_=0;
    std::vector<garlic::User> users_;
    std::vector<std::string> profiles_, device_roots_, source_ids_, source_names_;

  public:
    explicit SaveCloud(app::Context &context) : context_(context)
    {
        list_.style.theme = ui::themes().front();
        list_.style.theme.accent = gfx::Color::rgb(0x67e8c0);
        list_.style.title_size = 28;
        list_.style.subtitle_size = 23;
        list_.style.row_height = 98;
        list_.style.cards = true;
        list_.set_bounds({96, 215, 850, 674});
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
        if(const auto *sample=std::getenv("SAVECLOUD_QR_PREVIEW")){
            auto fixture=j::parse(sample);
            if(fixture.error.empty())apply_phone(fixture.root);
        }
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
              "external" },
            {"PPSA99310","20231230-100000_PPSA99310_all_enc.zip","/test/file",{},"external",{}, {},{},10500000},
            {"PPSA99310","20231230-100000_PPSA99310_all_enc.zip",{},"test","Google Drive",{}, {},{},10500000}};
        auto console=backups_[2];console.location="console";console.path="/test/console";console.integrity="ok";backups_.push_back(console);
        complete_=authorized_=true;
        home();
#else
        task_ = Task::startup;
        worker_.start(garlic::Job{garlic::JobType::startup});
        home();
#endif
    }
    void shutdown() override
    {
        clear_art();
        worker_.stop();
    }
    std::span<const app::TourStep> tour() const override
    {
        return kTour;
    }
    void update(const InputFrame &input, float dt, app::Feedback &feedback) override
    {
        clock_ += dt;
#if !defined(__linux__)
        qr_due_-=dt;
        qr_age_+=dt;
        if(qr_age_>14)clear_qr();
        if(ready_ && task_==Task::none && (page_==Page::home || page_==Page::phone))
            poll_qr();
#endif
        if (task_ != Task::none) elapsed_ += dt;
        poll_ += dt;
        garlic::Result result;
        if (worker_.try_result(&result))
        {
            if (result.type == garlic::JobType::load_icon) {
                if(result.save_name.starts_with("catalog:")) receive_catalog(result);
                else if(result.save_name.starts_with("qr:")){
                    qr_pending_=false;
                    if(result.save_name=="qr:"+std::to_string(qr_generation_)){
                        auto doc=j::parse(result.response_body);
                        if(!doc.error.empty()||!doc.root.member("mode"))clear_qr();
                        else apply_phone(doc.root);
                    }
                }
                else receive_art(result);
                return;
            }
            if (dismissed_)
            {
                dismissed_ = false;
                error_.clear();
                task_ = Task::none;
                message_ = "Consulta finalizada. Nenhum save alterado.";
            }
            else receive(result);
            list_.update(dt);
            dialog_.update(dt);
            return;
        }
        if ((task_ == Task::prepare || task_ == Task::validate || task_ == Task::cloud ||
             task_ == Task::users) && input.is_pressed(Action::back))
        {
            dismissed_ = true;
            task_ = Task::none;
            message_ = "Consulta terminando em segundo plano. Nenhum save foi restaurado.";
            home();
            return;
        }
        if (dialog_.is_open())
        {
            const auto event = dialog_.handle(input, feedback);
            if (event == ui::Event::activated && dialog_.choice() == 1 && deleting_)
            {
                deleting_ = false;
                done_=0;
                remove_next();
            }
            else if(deleting_ && !dialog_.is_open()){
                deleting_=false;if(all_pending_)picked_.clear();all_pending_=false;
            }
            else if (event == ui::Event::activated && dialog_.choice() == 1 && confirm_restore_)
            {
                confirm_restore_ = false;
                if(!validated_)return;
                auto body=parameters();body.pop_back();body+=",\"confirm_selected\":true}";
                request(Task::commit,"/api/savecloud/restore/commit",std::move(body));
            }
        }
        else if (task_ == Task::none)
        {
            if(page_==Page::backups&&focused()&&input.is_pressed(Action::menu)){
                selected_=*focused();history_focus_=list_.focus();
                delete_game(feedback);return;
            }
            if(page_==Page::versions && focused()){
                if(multi_&&input.is_pressed(Action::west)){actions(list_.focus());return;}
                if(input.is_pressed(Action::menu)){multi_=true;show_versions(*focused());return;}
                if(input.is_pressed(Action::north)&&!picked_.empty()){selected_=*focused();history_focus_=list_.focus();ask_delete(feedback);return;}
            }
            if(page_==Page::actions){
                if(!multi_&&(input.is_pressed(Action::page_prev)||input.is_pressed(Action::page_next))){
                    change_source(input.is_pressed(Action::page_next)?1:-1);return;
                }
                if(input.is_pressed(Action::menu)){multi_=true;show_versions(selected_);return;}
                if(input.is_pressed(Action::north)&&!picked_.empty()){ask_delete(feedback);return;}
            }
            const auto event = list_.handle(input, feedback);
            if (event == ui::Event::cancelled)
            {
                if(page_==Page::phone){options();list_.set_focus(4,true);return;}
                if(page_==Page::review){confirm_restore_=false;error_.clear();card();return;}
                if(page_==Page::actions){error_.clear();show_versions(selected_);return;}
                if(page_==Page::versions){if((multi_||!picked_.empty())&&focused()){multi_=false;picked_.clear();show_versions(*focused());return;}multi_=false;picked_.clear();error_.clear();show_backups();return;}
                auth_code_.clear();
                error_.clear();
                message_ = "Escolha uma opção.";
                home();
                return;
            }
            if (event == ui::Event::activated)
                activate(list_.focus(), feedback);
            if (task_ == Task::none && page_ == Page::drive && !auth_code_.empty() && poll_ > 5)
            {
                poll_ = 0;
                request(Task::auth_poll, "/api/savecloud/drive/poll", "{}");
            }
        }
        preview(input,dt);
        list_.update(dt);
        dialog_.update(dt);
    }
    void draw(app::Frame &frame) const override
    {
        frame.backdrop.mode = gfx::BackdropMode::gradient;
        for (auto &c : frame.backdrop.colors)c=gfx::Color::rgb(0x091326);
        const auto mint=gfx::Color::rgb(0x62e4c6),muted=gfx::Color::rgb(0x9eb2cc);
        auto &g=frame.scene;
        g.circle(116,78,13,mint);g.circle(133,70,17,mint);g.circle(151,79,12,mint);
        g.rounded_rect({113,77,38,14},6,mint);
        ui::text(g,context_.fonts.semibold,"SaveCloud",180,90,33,mint);
        const char *heading=page_==Page::home?"Meus saves":page_==Page::options?"Configurações":page_==Page::phone?"Acesso pelo celular":
            page_==Page::backups?"Biblioteca":page_==Page::versions?(multi_?"Selecionar versões":"Histórico de backups"):
            page_==Page::actions?"Backup selecionado":page_==Page::drive?"Google Drive":
            page_==Page::sources?"Criar backup":page_==Page::devices?"Disco externo":"Detalhes do backup";
        ui::text(g,context_.fonts.display,heading,96,168,51,gfx::Color::rgb(0xf4f7fd));
        ui::Canvas canvas{frame.scene,context_.fonts,frame.glass_texture,clock_};
        list_.draw(canvas);
        draw_panel(frame);
        const std::string status =
            task_ != Task::none ? message_ + " · " + std::to_string(static_cast<int>(elapsed_)) + " s" : (!error_.empty() ? error_ : message_);
        ui::paragraph(frame.scene, context_.fonts.regular, status, 98, 943, 23, 1720, 32,
                      !error_.empty() ? gfx::Color::rgb(0xffbdaf) : muted, 2);
        ui::text(frame.scene, context_.fonts.regular, page_==Page::backups?"X  Abrir jogo       Options  Excluir todos os backups do jogo       O  Voltar       <  >  Fotos":page_==Page::versions?(multi_?"X  Marcar / desmarcar       Quadrado  Locais       Triângulo  Excluir       O  Cancelar":picked_.empty()?"X  Abrir versão       Options  Selecionar várias       O  Voltar       <  >  Fotos":"X  Abrir versão       Triângulo  Excluir marcadas       O  Sair da seleção"):page_==Page::actions&&multi_?"X  Marcar / desmarcar       Triângulo  Excluir       O  Voltar à seleção":page_==Page::actions?"X  Selecionar       L1 / R1  Trocar origem       O  Histórico       <  >  Fotos":total_>1?"X  Selecionar       O  Voltar       <  >  Alternar fotos":"X  Selecionar       O  Voltar", 98, 1030, 23,
                 muted);
        frame.glass = dialog_.visible();
        ui::Canvas overlay{frame.overlay, context_.fonts, frame.glass_texture, clock_};
        dialog_.draw(overlay);
    }

  private:
    static std::string date(const sc::Backup &b)
    {
        const auto &n=b.name;
        if(n.size()<15||n[8]!='-')return "Data não disponível";
        return n.substr(6,2)+"/"+n.substr(4,2)+"/"+n.substr(0,4)+"   "+n.substr(9,2)+":"+n.substr(11,2)+":"+n.substr(13,2);
    }
    void fetch_catalog()
    {
        garlic::Job job{garlic::JobType::load_icon};
        job.save_name="catalog:"+std::to_string(generation_);
        job.request_path="/api/savecloud/drive/backups";
        if(!next_page_.empty())job.request_path+="?page_token="+garlic::percent_encode(next_page_);
        checking_=worker_.start(job);
    }
    void receive_catalog(const garlic::Result &result)
    {
        if(result.save_name!="catalog:"+std::to_string(generation_))return;
        checking_=false;
        auto doc=j::parse(result.response_body);
        if(!doc.error.empty() || !j::array(doc.root,"files"))return;
        auto found=sc::parse_backups(doc.root,true);
        backups_.insert(backups_.end(),found.begin(),found.end());
        sc::resolve_library(backups_,source_catalog_);
        auto token=str(doc.root,"nextPageToken");
        if(!token.empty() && token==next_page_)return;
        next_page_=token;
        complete_=token.empty();
        if(!complete_ && ++pages_<100)fetch_catalog();
        if(page_==Page::backups&&!backups_.empty()){
            auto prev=focused()?*focused():sc::Backup{};
            show_backups();
            for(std::size_t i=0;i<listed_backups_.size();++i)if(sc::same_game(listed_backups_[i],prev))list_.set_focus(static_cast<int>(i),true);
        }
        else if(page_==Page::versions&&focused())show_versions(*focused());
        else if(page_==Page::actions&&!dialog_.is_open()&&task_==Task::none)card();
    }
    std::string destinations(const sc::Backup &b) const
    {
        bool local=b.location=="console",disk=b.location=="external",cloud=!b.drive_id.empty();
        for(const auto &other:backups_)if(sc::same_archive(b,other)){
            local|=other.location=="console";
            disk|=other.location=="external";
            cloud|=!other.drive_id.empty();
        }
        std::string label=local?"Console":"";
        if(disk)label+=label.empty()?"HD externo":"  ·  HD externo";
        if(cloud)return label.empty()?"Google Drive":label+"  ·  Google Drive";
        if(checking_)return label+"  ·  Consultando Drive…";
        if(!authorized_ || !complete_ || !b.bytes)return label+"  ·  Drive sem confirmação";
        return label+"  ·  Não encontrado no Drive";
    }
    static std::string place(const sc::Backup &b)
    {
        return b.location=="external"?"HD externo":b.location=="console"?"Console":b.location;
    }
    static std::string size_label(const sc::Backup &b)
    {
        if(!b.bytes)return "Tamanho indisponível";
        char n[48];
        std::snprintf(n,sizeof n,"%.1f MB",static_cast<double>(b.bytes)/1000000.0);
        std::string s(n);std::replace(s.begin(),s.end(),'.',',');return s;
    }
    const sc::Backup *focused() const
    {
        auto i=static_cast<std::size_t>(list_.focus());
        if(page_==Page::actions)return &selected_;
        if(page_==Page::backups&&i<listed_backups_.size())return &listed_backups_[i];
        if(page_==Page::versions&&i<versions_.size())return &versions_[i];
        return nullptr;
    }
    void clear_art()
    {
        if(texture_&&context_.texture_destructor)context_.texture_destructor(texture_);
        texture_=0;notes_.clear();caption_.clear();
    }
    void preview(const InputFrame &input,float dt)
    {
        auto b=focused();
        std::string key=b?(b->drive_id.empty()?b->path:b->drive_id):"";
        if(key!=art_key_){
            art_key_=key;clear_art();slot_=0;total_=0;delay_=0.24f;wanted_=b!=nullptr;
        }
        if(!b)return;
        if(total_>1&&!dialog_.is_open()&&task_==Task::none&&
          (input.is_pressed(Action::right)||input.is_pressed(Action::left))){
            slot_=(slot_+(input.is_pressed(Action::right)?1:total_-1))%total_;
            clear_art();wanted_=true;delay_=0.10f;
        }
        delay_-=dt;
        if(!wanted_||waiting_||delay_>0||task_!=Task::none)return;
        wanted_=false;
#if !defined(__linux__)
        std::string path=b->path;
        if(path.empty()&&b->bytes)
            for(const auto &copy:backups_)
                if(copy.drive_id.empty()&&sc::same_archive(copy,*b)){path=copy.path;break;}
        if(path.empty())return;
        garlic::Job job{garlic::JobType::load_icon};
        job.title_id=b->title;job.save_name=key+"#"+std::to_string(slot_);
        job.request_path="/api/savecloud/preview";
        job.request_body="{\"path\":"+sc::quote(path)+",\"title_id\":"+sc::quote(b->title)+",\"index\":"+std::to_string(slot_)+"}";
        waiting_=worker_.start(job);
#endif
    }
    void receive_art(const garlic::Result &r)
    {
        waiting_=false;
        if(r.save_name!=art_key_+"#"+std::to_string(slot_))return;
        if(!r.account_id.empty())total_=std::clamp(std::atoi(r.account_id.c_str()),0,32);
        notes_=r.response_body;caption_=r.message;
        if(!r.image.rgba.empty()&&r.image.height>0&&context_.texture_factory){
            texture_=context_.texture_factory(r.image.width,r.image.height,r.image.rgba.data());
            aspect_=static_cast<float>(r.image.width)/static_cast<float>(r.image.height);
        }
    }
    void options()
    {
        page_=Page::options;
        items({row("Música de fundo",context_.settings.music_volume?"Ligada":"Desligada"),
               row("Backup automático e disco externo",automatic_?"Ao fechar o jogo":"Configurar"),
               row("Conta Google Drive",authorized_?"Conta conectada":"Conectar conta"),
               row("Atualizar catálogo","Recarregar cópias locais"),
               row("Acessar pelo celular","QR Code, usuário e permissões"),
               row("Voltar")});
    }
    void clear_qr(){
        phone_url_.clear();phone_bits_.clear();phone_pin_.clear();
    }
    void apply_phone(const j::Value &v){
        phone_mode_=str(v,"mode");phone_rights_=str(v,"rights");
        phone_bits_=str(v,"qr");phone_url_=str(v,"url");phone_user_=str(v,"account");
        phone_pin_=str(v,"pin");fingerprint_=str(v,"fingerprint");
        if((phone_mode_!="1" && phone_mode_!="2")||phone_bits_.size()!=1089||
           phone_bits_.find_first_not_of("01")!=std::string::npos||phone_url_.empty())clear_qr();
        qr_age_=0;qr_due_=4;
    }
    void poll_qr(){
        if(qr_pending_||qr_due_>0)return;
        garlic::Job job{garlic::JobType::load_icon};
        job.request_path="/api/savecloud/mobile";
        job.request_body="{\"action\":\"status\"}";
        job.save_name="qr:"+std::to_string(qr_generation_);
        qr_pending_=worker_.start(job);qr_due_=4;
    }
    void phone(const std::string &action)
    {
        ++qr_generation_;
        request(Task::phone,"/api/savecloud/mobile","{\"action\":"+sc::quote(action)+"}");
    }
    void draw_panel(app::Frame &f) const
    {
        auto &g=f.scene;
        const auto ink=gfx::Color::rgb(0xf4f8ff), muted=gfx::Color::rgb(0xb3c4da), mint=gfx::Color::rgb(0x62e4c6);
        auto text=[&](float x,float y,float sz,const std::string &s,gfx::Color color){
            ui::text(g,context_.fonts.semibold,s,x,y,sz,color);};
        auto para=[&](float x,float y,float sz,const std::string &s,int lines){
            ui::paragraph(g,context_.fonts.regular,s,x,y,sz,746,sz+8,ink,lines);};
        g.gradient_rect({1000,215,824,682},28,gfx::Color::rgb(0x162943),gfx::Color::rgb(0x101f36));
        auto draw_qr=[&](float left,float top,float scale){
            g.rounded_rect({left,top,41*scale,41*scale},scale,gfx::Color::rgb(0xffffff));
            for(int y=0;y<33;y++)for(int x=0;x<33;x++){
                if(phone_bits_[33*y+x]!='1')continue;
                int start=x;
                while(x<32&&phone_bits_[33*y+x+1]=='1')++x;
                g.rounded_rect({left+(4+start)*scale,top+(4+y)*scale,(x-start+1)*scale,scale},0,gfx::Color::rgb(0x000000));
            }
        };
        if(page_==Page::phone){
            text(1040,278,24,phone_mode_=="0"?"ACESSO DESLIGADO":phone_mode_=="1"?"ACESSO ABERTO NA REDE LOCAL":"USUÁRIO E SENHA",mint);
            if(phone_mode_=="0"){para(1040,350,28,"Escolha como deseja acessar a biblioteca pelo celular. O modo aberto permite que qualquer pessoa na rede use as permissões escolhidas.",5);return;}
            if(phone_bits_.empty()){para(1040,350,26,"Aguardando conexão de rede…",2);return;}
            draw_qr(1227,306,9);
            text(1040,718,27,phone_url_,ink);
            if(!phone_pin_.empty())text(1040,763,24,"Código de cadastro   "+phone_pin_+"   ·   5 minutos",mint);
            else text(1040,763,22,phone_mode_=="1"?"Aponte a câmera do celular conectado à mesma rede.":"Conta local   "+phone_user_,muted);
            if(phone_mode_=="2")text(1040,807,19,"Certificado SHA-256   "+fingerprint_.substr(0,24)+"...",muted);
            text(1040,855,22,phone_rights_=="2"?"Backup, restauração e exclusão":"Backup e restauração sem exclusão",mint);
            return;
        }
        const auto *b=focused();
        if(b){
            const auto name=b->game_name.empty()?sc::display_title(b->title):b->game_name;
            text(1040,259,21,sc::protected_point(*b)?"PONTO PROTEGIDO":"CÓPIA DE SEGURANÇA",mint);
            text(1320,259,18,destinations(*b),ink);
            para(1040,307,31,name,2);
            const bool exact=(b->drive_id.empty());
            if(texture_){
                g.rounded_rect({1040,370,744,300},16,gfx::Color::rgb(0x091323));
                const float w=std::min(744.f,300.f*aspect_),h=w/aspect_;
                g.image(texture_,{1412-w/2,520-h/2,w,h},gfx::kFullUv,gfx::Color::rgb(0xffffff),12);
                text(1040,703,20,exact?caption_:"Referência da cópia local",mint);
                if(total_>1)text(1522,703,20,"<   "+std::to_string(slot_+1)+" / "+std::to_string(total_)+"   >",ink);
            }else{
                g.rounded_rect({1040,370,744,300},16,gfx::Color::rgb(0x0b192c));
                bool pending=wanted_||waiting_;
                text(1068,415,20,pending?"LENDO O BACKUP":!notes_.empty()?(exact?"PROGRESSO SALVO":"PROGRESSO DA CÓPIA LOCAL"):"PRÉVIA INDISPONÍVEL",mint);
                if(!notes_.empty())ui::paragraph(g,context_.fonts.regular,notes_,1068,459,23,686,31,ink,7);
                else if(!pending)ui::paragraph(g,context_.fonts.regular,exact?"Não encontrei uma imagem da partida neste backup.":"Sem imagem local correspondente a esta cópia do Drive.",1068,474,26,676,36,muted,3);
                if(!notes_.empty())text(1040,703,20,"Este backup não inclui uma foto da cena.",muted);
            }
            g.line(1040,726,1784,726,1,gfx::Color::rgb(0x354863));
            text(1040,765,21,"DATA E HORA DO BACKUP",muted);text(1525,765,21,"TAMANHO",muted);
            text(1040,805,28,date(*b),ink);text(1525,805,28,size_label(*b),ink);
            text(1040,859,22,(b->version.empty()?"Versão não informada":"Versão "+b->version),muted);
            if(!b->integrity.empty())text(1040,897,20,b->integrity=="ok"?"Arquivo verificado":b->integrity=="failed"?"Falha na verificação. Confira outra cópia.":"Verificação automática pendente",b->integrity=="failed"?gfx::Color::rgb(0xffbdaf):muted);
            return;
        }
        if(page_==Page::home||page_==Page::options){
            text(1044,283,22,"PROTEÇÃO DO PROGRESSO",mint);
            const bool qr=page_==Page::home && phone_bits_.size()==1089;
            if(qr){
                draw_qr(1521,244,5);
                const auto &font=context_.fonts.semibold;
                const float sz=24.f*std::min(1.f,350.f/std::max(1.f,font.measure(phone_url_,24.f)));
                text(1623.5f-font.measure(phone_url_,sz)*0.5f,486,sz,phone_url_,mint);
            }
            text(1044,qr?350:366,qr?39:44,automatic_?"Backup automático":"Backup manual",ink);
            if(qr)ui::paragraph(g,context_.fonts.regular,automatic_?"Ao fechar o jogo, o serviço verifica os saves.":"Você pode ativar a proteção em Configurações.",1044,402,24,446,32,ink,2);
            else para(1044,420,25,automatic_?"Ao fechar o jogo, o serviço verifica os saves.":"Você pode ativar a proteção em Configurações.",2);
            for(int i=0;i<3;i++){
                float y=qr?565.f+i*89.f:531.f+i*100.f;
                bool on=i==0?ready_:i==1?connected_:authorized_&&drive_enabled_;
                g.line(1044,y-51,1780,y-51,1,gfx::Color::rgb(0x354863));
                g.circle(1054,y-9,7,on?mint:muted);
                text(1085,y,26,i==0?"Console":i==1?"Disco externo":"Google Drive",ink);
                text(1470,y,24,i==0?(ready_?"Catálogo pronto":"Aguardando"):i==1?(on?"Conectado":external_enabled_?"Desconectado":"Desativado"):(on?(checking_?"Consultando...":!complete_?"Verificar conexão":only_drive_?"Somente Google Drive":"Conectado"):"Verificar conta"),on?mint:muted);
            }
            text(1044,846,22,"PS5 SaveCloud   /   1.0",muted);
            return;
        }
        text(1040,280,23,page_==Page::review?"REVISÃO DO BACKUP":page_==Page::drive?"GOOGLE DRIVE":"INFORMAÇÕES",mint);
        std::string help="Selecione uma opção na lista.";
        if(page_==Page::review)help=plan_;
        if(page_==Page::sources)help="Escolha o jogo para criar uma cópia. Feche o jogo antes de começar.";
        if(page_==Page::drive)help=auth_code_.empty()?"Consulte a cópia na nuvem ou conecte sua conta Google.":"No celular, abra "+auth_url_+"\n\nCódigo: "+auth_code_;
        if(page_==Page::devices)help="Selecione o disco que deve receber as cópias ao fechar o jogo.";
        para(1040,344,25,help,16);
    }

    void items(std::vector<ui::ListItem> rows)
    {
        list_.set_items(std::move(rows));
        list_.set_focus(0, true);
    }
    void home()
    {
        page_ = Page::home;
        confirm_restore_ = false;
        items({row("Biblioteca", "Consultar, recuperar ou excluir cópias"),
               row("Criar backup", "Salvar o progresso de um jogo"),
               row("Google Drive", "Ver backups da nuvem"),
               row("Configurações", "Som, armazenamento e preferências"),
               row("Sair")});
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
            validated_=true;review(false);
            message_="Prévia no PC. Nenhum save foi alterado.";
            return;
        }
        (void)path;
        (void)body;
        error_ = "Prévia: esta ação exige o aplicativo instalado no PS5.";
#else
        if (dismissed_) { error_ = "Aguarde a consulta anterior terminar."; return; }
        garlic::Job job{garlic::JobType::savecloud_request};
        job.request_path = std::move(path);
        job.request_body = std::move(body);
        if (worker_.start(job))
        {
            task_ = task;
            error_.clear();
            elapsed_ = 0;
            message_ = task == Task::prepare ? "Lendo e verificando " + size_label(selected_) + " de " + place(selected_) :
                       task == Task::validate ? "Comparando saves em uma cópia temporária. Aguarde" :
                       task == Task::commit ? "Restaurando. Não desligue o PS5" :
                       task == Task::cloud ? "Consultando Google Drive" :
                       task == Task::trash ? "Movendo a cópia para a lixeira" : "Consultando o serviço";
        }
        else
        {
            error_ = "Serviço ocupado. Tente novamente.";
        }
#endif
    }
    void show_backups()
    {
        page_ = Page::backups;
        sc::resolve_library(backups_,source_catalog_);
        listed_backups_.clear();
        for(const auto &b:backups_){
            auto it=std::find_if(listed_backups_.begin(),listed_backups_.end(),[&](const auto &x){return sc::same_game(x,b);});
            if(it==listed_backups_.end())listed_backups_.push_back(b);
            else if(b.name.substr(0,15)>it->name.substr(0,15))*it=b;
        }
        std::stable_sort(listed_backups_.begin(),listed_backups_.end(),[](const auto &a,const auto &b){return a.name.substr(0,15)>b.name.substr(0,15);});
        message_="Selecione um jogo para ver todas as versões.";
        std::vector<ui::ListItem> rows;
        for (const auto &b : listed_backups_)
            rows.push_back(row(b.game_name.empty() ? sc::display_title(b.title) : b.game_name,
                               date(b)));
        if (rows.empty())
        {
            auto empty =
                row(checking_?"Consultando Google Drive...":"Nenhum backup encontrado", "Conecte o disco externo ou confira o Drive");
            empty.disabled = true;
            rows.push_back(empty);
        }
        items(std::move(rows));
    }
    bool marked(const sc::Backup &b) const
    {
        return std::any_of(picked_.begin(),picked_.end(),[&](const auto &x){return sc::same_copy(x,b);});
    }
    void delete_game(app::Feedback &feedback)
    {
        if(checking_||(authorized_&&!complete_)||(drive_enabled_&&!authorized_)){
            message_="Aguarde a consulta do Drive ou atualize o catálogo antes de excluir tudo.";return;
        }
        if(external_enabled_&&!connected_){message_="Conecte o HD configurado para excluir todos os backups.";return;}
        picked_=sc::game_copies(backups_,selected_);
        ask_delete(feedback,true);
    }
    bool multi_=false,all_pending_=false;
    void ask_delete(app::Feedback &feedback,bool all=false)
    {
        if(picked_.empty())return;
        all_pending_=all;
        unsigned console=0,hd=0,drive=0;
        for(const auto &b:picked_){
            if(!b.drive_id.empty())++drive;
            else if(b.location=="external")++hd;
            else ++console;
        }
        deleting_=true;confirm_restore_=false;
        ui::DialogContent content;
        content.icon=ui::StatusKind::warning;
        content.title=all?"Excluir todos os backups?":picked_.size()==1?"Excluir esta cópia?":"Excluir "+std::to_string(picked_.size())+" cópias?";
        const auto &first=picked_.front();
        content.body=(first.game_name.empty()?sc::display_title(first.title):first.game_name);
        std::vector<std::string> editions;
        for(const auto &b:picked_)if(std::find(editions.begin(),editions.end(),b.title)==editions.end())editions.push_back(b.title);
        if(editions.size()>1)content.body+="   ·   "+std::to_string(editions.size())+" edições";
        if(all)content.body+="\nInclui cópias protegidas e pré-restauração disponíveis.";
        else if(picked_.size()==1)content.body+="  ·  "+date(first);
        if(console||hd)content.body+="\nExclusão definitiva   ·   Console "+std::to_string(console)+"   ·   HD externo "+std::to_string(hd);
        if(drive)content.body+="\nLixeira do Google Drive   ·   "+std::to_string(drive);
        content.body+="\nO save em uso será preservado.";
        content.buttons={{"Cancelar"},{"Excluir",ui::ButtonKind::primary,true}};
        dialog_.open(content,feedback);
    }
    void remove_next()
    {
        if(picked_.empty())return;
        const auto &b=picked_.back();
        request(Task::trash,"/api/savecloud/trash",
            "{\"path\":"+sc::quote(b.path)+",\"drive_id\":"+sc::quote(b.drive_id)+
            ",\"title_id\":"+sc::quote(b.title)+",\"name\":"+sc::quote(b.name)+
            ",\"before_restore\":"+(b.name.ends_with("_before_restore.zip")?"true":"false")+",\"purge_local\":"+(b.drive_id.empty()?"true":"false")+
            ",\"expected_bytes\":"+sc::quote(std::to_string(b.bytes))+"}");
        if(task_==Task::trash)message_="Limpando cópia "+std::to_string(done_+1)+" de "+std::to_string(done_+picked_.size());
        else finish_cleanup(false);
    }
    void finish_cleanup(bool ok)
    {
        bool library=page_==Page::backups;
        multi_=false;all_pending_=false;picked_.clear();
        if(library){
            show_backups();
            if(!listed_backups_.empty())list_.set_focus(std::clamp(history_focus_,0,static_cast<int>(listed_backups_.size())-1),true);
        }else show_versions(selected_);
        if(!library&&!versions_.empty()&&!std::any_of(versions_.begin(),versions_.end(),[&](const auto &x){return sc::same_copy(x,selected_)||sc::same_archive(x,selected_);}))
            list_.set_focus(std::clamp(history_focus_,0,static_cast<int>(versions_.size())-1),true);
        message_="Cópias removidas nesta operação   "+std::to_string(done_)+". O save ativo foi preservado.";
        if(!ok)error_="Limpeza interrompida após "+std::to_string(done_)+" confirmação(ões). Atualize o catálogo antes de tentar novamente.";
    }
    void show_versions(sc::Backup game)
    {
        page_ = Page::versions;
        versions_ = sc::game_copies(backups_,game);
        std::stable_sort(versions_.begin(),versions_.end(),[](const auto &a,const auto &b){return a.name.substr(0,15)>b.name.substr(0,15);});
        {
            std::vector<sc::Backup> unique;
            auto rank=[](const auto &b){return b.location=="console"?0:b.drive_id.empty()?1:2;};
            for(const auto &b:versions_){
                auto it=std::find_if(unique.begin(),unique.end(),[&](const auto &x){return sc::same_archive(x,b);});
                if(it==unique.end())unique.push_back(b);
                else if(rank(b)<rank(*it))*it=b;
            }
            versions_=std::move(unique);
        }
        std::vector<ui::ListItem> rows;
        for(const auto &b:versions_){
            auto n=std::count_if(picked_.begin(),picked_.end(),[&](const auto &x){return sc::same_copy(x,b)||sc::same_archive(x,b);});
            std::string mark;
            if(multi_){
                bool partial=n&&std::any_of(backups_.begin(),backups_.end(),[&](const auto &x){return sc::same_archive(x,b)&&!marked(x);});
                mark=!n?"[  ]   ":partial?"[-]   ":"[X]   ";
            }
            rows.push_back(row(mark+date(b)+(b.name.ends_with("_before_restore.zip")?"   ·   Pré-restauração":"")+(n&&!multi_?"     ·     "+std::to_string(n)+" para excluir":""),destinations(b)));
        }
        if(rows.empty()){auto line=row("Nenhuma cópia restante","Volte à biblioteca");line.disabled=true;rows.push_back(line);}
        message_=picked_.empty()?"Abra uma versão para restaurar ou excluir cópias.":std::to_string(picked_.size())+" cópia(s) marcada(s). Abra outra versão para marcar mais locais.";
        if(multi_)message_=picked_.empty()?"X marca todos os locais da versão. Quadrado escolhe os locais.":std::to_string(picked_.size())+" cópia(s) marcada(s). Triângulo para conferir antes de excluir.";
        items(std::move(rows));
        for(std::size_t i=0;i<versions_.size();++i)
            if((sc::same_archive(versions_[i],game))||sc::same_copy(versions_[i],game))list_.set_focus(static_cast<int>(i),true);
    }
    std::string parameters() const
    {
        return "{\"token\":" + sc::quote(token_) + ",\"source_uid\":" + sc::quote(source_uid_) +
               ",\"target_uid\":" + sc::quote(target_uid_) +
               ",\"target_title\":" + sc::quote(target_title_) + "}";
    }
    void actions(int index)
    {
        history_focus_=index;
        selected_=versions_.at(static_cast<std::size_t>(index));
        error_.clear();card();
    }
    void toggle_version(sc::Backup version)
    {
        auto copies=sc::game_copies(backups_,version);
        std::erase_if(copies,[&](const auto &b){return !sc::same_archive(b,version)&&!sc::same_copy(b,version);});
        sc::toggle_copies(picked_,copies);
        show_versions(version);
    }
    void change_source(int dir)
    {
        for(std::size_t i=0;i<origins_.size();++i)if(sc::same_copy(origins_[i],selected_)){
            selected_=origins_[(i+origins_.size()+dir)%origins_.size()];
            card();return;
        }
    }
    void card(int focus=0)
    {
        page_=Page::actions;
        origins_.clear();
        for(const auto &b:backups_)if(sc::same_copy(b,selected_)||sc::same_archive(b,selected_)){
            if(!std::any_of(origins_.begin(),origins_.end(),[&](const auto &x){return sc::same_copy(x,b);}))origins_.push_back(b);
        }
        std::stable_sort(origins_.begin(),origins_.end(),[](const auto &a,const auto &b){
            auto rank=[](const auto &x){return x.location=="console"?0:x.drive_id.empty()?1:2;};return rank(a)<rank(b);
        });
        std::vector<ui::ListItem> rows;
        if(!multi_)rows.push_back(row("Restaurar",place(selected_)+"   ·   "+date(selected_)));
        for(const auto &b:origins_){
            auto state=b.integrity=="failed"?"   ·   Falha na verificação":b.integrity=="ok"?"   ·   Verificada":"";
            rows.push_back(row(std::string(marked(b)?"[X]    ":"[  ]    ")+place(b),std::string(marked(b)?"Marcada para excluir":"Marcar para excluir")+state));
        }
        if(!picked_.empty())rows.push_back(row("Excluir",picked_.size()==1?"1 cópia selecionada":std::to_string(picked_.size())+" cópias selecionadas"));
        message_=multi_?"Escolha os locais desta versão. Volte para continuar marcando.":"L1 e R1 escolhem de onde restaurar. Marque apenas os locais que deseja excluir.";
        items(std::move(rows));list_.set_focus(focus,true);
    }
    void mark_origin(int index)
    {
        auto b=origins_.at(static_cast<std::size_t>(multi_?index:index-1));
        if(marked(b))std::erase_if(picked_,[&](const auto &x){return sc::same_copy(b,x);});
        else{
            if(!picked_.empty()&&(!sc::same_game(b,picked_.front()))){
                message_="Selecione um jogo por vez.";return;
            }
            picked_.push_back(b);
        }
        card(index);
    }
    void begin_restore()
    {
        validated_=confirm_restore_=false;
        token_.clear();
        error_.clear();
            deleting_ = false;
            request(Task::prepare, "/api/savecloud/restore/prepare",
                    selected_.drive_id.empty()
                        ? "{\"path\":" + sc::quote(selected_.path) + "}"
                        : "{\"drive_id\":" + sc::quote(selected_.drive_id) + "}");
    }
    void review(bool start=true)
    {
        page_ = Page::review;
        message_ = "Verificando a versão selecionada. O save atual continua intacto.";
        if(start)validated_=false;
        std::string user=target_uid_;
        for(const auto &u:users_)if(u.id==target_uid_)user=u.name;
        const std::string catalogue=online_identity_=="matched"?"Edições identificadas no catálogo":online_identity_=="unavailable"?"Catálogo indisponível":online_identity_=="different"?"Catálogo divergente":"";

        plan_ =
            "Jogo: " +
            (selected_.game_name.empty() ? sc::display_title(selected_.title)
                                         : selected_.game_name) +
            "\nBackup: " + date(selected_) + " · " + place(selected_) +
            "\nPerfil de origem: " + (source_uid_.empty() ? "Save do port" : source_uid_) +
            "\nPerfil no PS5: " + user + (target_title_==selected_.title?"":"\nDestino: edição instalada") +
            (selected_.version.empty() ? "" : "\nVersão do backup: " + selected_.version) +

            (catalogue.empty()?std::string{}:"\n"+catalogue) + (validated_ ? "\nCompatibilidade verificada." : "\nCompatibilidade ainda não confirmada.") +
            "\n\nMantenha o jogo fechado. O SaveCloud preserva o estado atual antes da troca.";
        auto restore=row("Restaurar este save",place(selected_)+"   ·   "+user);
        restore.disabled=!validated_;
        items({restore,row("Voltar")});
        if(!validated_)list_.set_focus(1,true);
#if !defined(__linux__)
        if(start)request(Task::validate,"/api/savecloud/restore/validate_native",parameters());
#endif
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
                     row(checking_ ? "Consultando Google Drive..." : next_page_.empty() ? "Atualizar backups do Drive" : "Carregar mais backups", "Consultar arquivos da conta autorizada")});
            }
            else if(index==3)options();
            else if(index==4){
#if !defined(__linux__)
                sys::quit();
#endif
            }
        }
        else if(page_==Page::options)
        {
            if(index==0){
                context_.settings.music_volume=context_.settings.music_volume?0:4;
                context_.settings_changed=true;
                message_=context_.settings.music_volume?"Música ligada.":"Música desligada.";
                error_.clear();options();
            }else if(index==1)request(Task::devices,"/api/savecloud/devices");
            else if(index==2){home();activate(2,feedback);}
            else if(index==3)request(Task::sources,"/api/savecloud/sources");
            else if(index==4)phone("status");
            else home();
        }
        else if(page_==Page::phone){
            static const char *actions[]={"status","private","setup","open","rights","off"};
            if(i<6)phone(actions[i]);
        }
        else if (page_ == Page::backups && i < listed_backups_.size())
            {multi_=false;picked_.clear();show_versions(listed_backups_[i]);}
        else if (page_ == Page::versions && i < versions_.size())
        {
            if(multi_)toggle_version(versions_[i]);else actions(index);
        }
        else if(page_==Page::actions){
            if(!multi_&&index==0){begin_restore();return;}
            if(i<origins_.size()+(multi_?0:1)){mark_origin(index);return;}
            ask_delete(feedback);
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
            if(index==0 && !validated_)return;
            else if(index==0){
                deleting_=false;confirm_restore_=true;
                ui::DialogContent content;
                content.icon=ui::StatusKind::warning;
                content.title="Restaurar este progresso?";
                content.body=(selected_.game_name.empty()?sc::display_title(selected_.title):selected_.game_name)+"  ·  "+date(selected_)+"  ·  "+place(selected_)+
                    "\nVamos preservar o save atual antes de substituí-lo. Não desligue o PS5.";
                content.buttons={{"Cancelar"},{"Restaurar",ui::ButtonKind::primary,true}};
                dialog_.open(content,feedback);
            }else card();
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
                if(checking_){message_="Consultando o Google Drive em segundo plano.";return;}
                complete_=false;
                if (next_page_.empty())
                    std::erase_if(backups_, [](const sc::Backup &b){ return !b.drive_id.empty(); });
                request(Task::cloud, "/api/savecloud/drive/backups"+(next_page_.empty()?std::string{}:"?page_token="+garlic::percent_encode(next_page_)));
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
        message_.clear();
        task_ = Task::none;
        if(previous==Task::trash){
            auto reply=j::parse(result.response_body);
            if(!result.error.empty()||!reply.error.empty()||!flag(reply.root,"ok")||picked_.empty()){
                finish_cleanup(false);return;
            }
            std::erase_if(backups_,[&](const auto &b){return sc::same_copy(b,picked_.back());});
            picked_.pop_back();++done_;
            if(picked_.empty())finish_cleanup(true);else remove_next();
            return;
        }
        if (!result.error.empty())
        {
            if(previous==Task::validate)review(false);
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
            if(previous==Task::validate)review(false);
            error_ = "Resposta inválida do serviço: " + doc.error;
            return;
        }
        if (j::has_error(doc.root, &error_))
        {
            if(previous==Task::validate)review(false);
            if (previous == Task::auth_poll)
                auth_code_.clear();
            return;
        }
        const auto &v = doc.root;
        if(previous==Task::phone){
            apply_phone(v);
            page_=Page::phone;
            message_=phone_mode_=="1"?"Qualquer pessoa da rede pode acessar. Desligue ao terminar se a rede for compartilhada.":
              phone_mode_=="2"?"Confira o certificado local. Para cadastrar, use o código no celular, crie usuário e senha.":"O monitor de backups continua funcionando.";
            items({row("Atualizar QR Code","O endereço também é atualizado automaticamente"),
                   row("Usar usuário e senha","Entrar com a conta local do SaveCloud"),
                   row("Criar ou trocar conta","Gerar código de cadastro por 5 minutos"),
                   row("Abrir sem senha","Qualquer pessoa na rede poderá restaurar"),
                   row("Permitir exclusão",phone_rights_=="2"?"Sim   ·   X para desativar":"Não   ·   X para ativar"),
                   row("Desligar acesso","Encerrar as sessões dos celulares")});
        }
        else if (previous == Task::sources)
        {
            source_ids_.clear();
            source_names_.clear();
            source_catalog_.clear();
            if(const auto *a=j::array(v,"sources")){
                std::vector<sc::Backup> available;
                for(const auto &s:a->elements){
                    sc::Backup b;
                    b.title=str(s,"id");b.game_name=str(s,"name");
                    b.game_key=str(s,"kind")=="port/recomp"?"port:":str(s,"kind")+":";
                    source_catalog_.push_back(b);
                    if(flag(s,"available")){
                        if(flag(s,"installed"))available.insert(available.begin(),b);
                        else available.push_back(b);
                    }
                }
                sc::resolve_library(available,source_catalog_);
                std::vector<std::string> keys;
                for(const auto &b:available)if(std::find(keys.begin(),keys.end(),b.game_key)==keys.end()){
                    keys.push_back(b.game_key);source_ids_.push_back(b.title);source_names_.push_back(b.game_name);
                }
            }
            request(Task::settings, "/api/savecloud/settings");
        }
        else if (previous == Task::settings)
        {
            automatic_ = flag(v, "auto_backup");
            external_enabled_ = flag(v, "external_enabled");
            connected_=flag(v,"external_connected");
            only_drive_=flag(v,"drive_only");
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
            next_page_.clear();
            backups_ = sc::parse_backups(v, false);
            sc::resolve_library(backups_,source_catalog_);
            ++generation_;pages_=0;complete_=checking_=false;
            poll_qr();
            if(authorized_)fetch_catalog();
            ready_ = true;
            message_ = "";
            home();
        }
        else if (previous == Task::cloud)
        {
            auto found = sc::parse_backups(v, true);
            backups_.insert(backups_.end(), found.begin(), found.end());
            next_page_ = str(v, "nextPageToken");
            complete_=next_page_.empty();
            ready_ = true;
            message_ = next_page_.empty() ? "Catálogo do Drive carregado." :
                "Há mais cópias. Abra Google Drive para buscar a próxima página.";
            show_backups();
        }
        else if (previous == Task::prepare)
        {
            online_identity_ = str(v, "online_identity");
            target_title_ = str(v, "target_title");
            if (target_title_.empty())
                target_title_ = selected_.title;
            if((selected_.game_name.empty()||selected_.game_name=="Jogo não identificado")&&!str(v,"game_name").empty()&&str(v,"game_name")!=selected_.title)selected_.game_name=str(v,"game_name");
            token_ = str(v, "token");
            if (token_.empty())
            {
                error_ = "O serviço não forneceu um plano de recuperação válido.";
                return;
            }
            target_uid_=str(v,"target_uid");
            profiles_.clear();
            source_uid_.clear();
            if (const auto *a = j::array(v, "profiles"))
                for (const auto &p : a->elements)
                    profiles_.push_back(p.text);
            if(profiles_.size()>1&&std::find(profiles_.begin(),profiles_.end(),target_uid_)!=profiles_.end()){
                source_uid_=target_uid_;request(Task::users,"/api/users");return;
            }
            if (profiles_.size() > 1)
            {
                page_ = Page::source_profile;
                message_ = "Escolha o perfil de origem do backup.";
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
            if(std::any_of(users_.begin(),users_.end(),[&](const auto &u){return u.id==target_uid_;})){
                review();return;
            }
            if (users_.size() == 1)
            {
                target_uid_ = users_.front().id;
                review();
                return;
            }
            page_ = Page::target_profile;
            message_ = "Selecione o perfil com X para revisar. Círculo volta ao menu.";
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
            validated_=flag(v,"ok");
            review(false);
            message_=validated_?"Verificação concluída. Nenhum save foi alterado.":"A verificação não foi concluída.";
        }
        else if(previous==Task::commit)
        {
            if(!flag(v,"ok")){error_="O serviço não confirmou a restauração.";return;}
            multi_=false;all_pending_=false;picked_.clear();show_versions(selected_);
            message_="Restauração concluída. Abra o jogo e confira o progresso.";
        }
        else if (previous == Task::devices)
        {
            page_ = Page::devices;
            device_roots_ = {""};
            std::vector<ui::ListItem> rows = {
                row("Ativar sem disco externo", "Somente Google Drive quando autorizado")};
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
