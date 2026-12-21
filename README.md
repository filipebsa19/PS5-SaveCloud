# PS5 SaveCloud

**Feche o jogo. Guarde o progresso. Escolha de onde continuar.**

O PS5 SaveCloud reúne saves nativos de PS5 e PS4, ports e recompilações em um só painel. O serviço acompanha o encerramento dos jogos e mantém um histórico de cópias no console. Você pode guardar outra cópia em um disco USB, no seu Google Drive ou nos dois.

[Como funciona](#como-funciona) · [Instalação](BUILD.md) · [Google Drive](#google-drive-opcional) · [Restaurar](#como-restaurar) · [Cadastrar um port](#e-se-o-zelda-estiver-em-outra-pasta)

> **0.5.0 · Edição comunitária em código-fonte.** Para PS5 com ambiente homebrew já funcional. Este repositório contém as alterações do SaveCloud e ferramentas de compilação local. Não inclui o aplicativo completo pré-compilado, dados de jogador, credenciais, jogos ou firmware. Projeto independente, sem vínculo com a Sony ou o Google.

> [!IMPORTANT]
> **Abra o Prospero Manager e mantenha-o em execução no PS5.** A instalação usa a porta local 7070. Após cada reinicialização, o autoloader do Prospero precisa estar ativo para iniciar o serviço `ps5-savecloud.elf`. Você pode deixar a interface do SaveCloud fechada durante o jogo.

**[Baixar o instalador ELF](https://github.com/filipebsa19/PS5-SaveCloud/releases/download/v0.5.0/PS5-SaveCloud-Installer.elf)** · Requer o pacote local [PS5-SaveCloud-App.zip](BUILD.md#instalador-separado). O ZIP de código-fonte do GitHub não serve para instalação.

## Como funciona

| Etapa | O que acontece |
| --- | --- |
| Durante o jogo | O serviço consulta o aplicativo em execução a cada 5 segundos. |
| Ao fechar | Aguarda 15 segundos para o jogo terminar de gravar. O serviço precisa continuar ativo e o PS5 ligado. |
| Ao salvar | Procura as origens registradas daquele título e cria uma cópia local. Os destinos opcionais dependem do disco disponível e da autorização do Drive. |
| Ao recuperar | Você escolhe uma versão e confere o perfil e o destino antes de aplicar. O histórico permite voltar a um ponto anterior à reinstalação. |

Uma queda de energia ou travamento pode impedir a última cópia. Confira a data da versão no destino antes de apagar dados. Uma cópia que só existe na memória interna não sobrevive à formatação.

## Primeira configuração

1. Abra o **Prospero Manager**, [compile o pacote atualizado](BUILD.md) e execute o instalador. Ele registra o serviço no autoloader do Prospero e ativa o backup ao fechar o jogo.
2. Em uma rede local confiável, abra `http://IP-DO-PS5:8083/` no navegador. Verifique **Jogos e perfis** e marque **Fazer backup quando eu fechar um jogo**.
3. Para guardar uma segunda cópia, selecione o disco em **Salvar também no disco externo**. O aplicativo usa a pasta `PS5-SaveCloud/backups` e um marcador para reconhecer o disco.
4. Selecione um jogo e use **Fazer backup dos selecionados**. Confira o novo arquivo em **Restaurar saves**. Repita após fechar um jogo para validar o modo automático.

### Como conferir o backup automático

Abra `http://IP-DO-PS5:8083/api/cloud/auto_status` em um dispositivo da rede local. Confira se `watcher_running` e `auto_enabled` estão em `true`. Sem abrir a interface do SaveCloud, inicie um jogo com progresso, mantenha-o aberto por pelo menos 20 segundos e feche-o normalmente. Confira o horário da nova cópia no destino. O aviso de início não confirma que o upload terminou.

Se a página não responder, confira no Prospero se o autoloader está habilitado e se há uma única entrada para `ps5-savecloud.elf`. O arquivo precisa ter o tamanho do serviço compilado. Se estiver vazio, feche os jogos, confirme que o serviço está parado e substitua apenas esse arquivo no Prospero pela cópia íntegra. Preserve `/data/savecloud` e seus backups. A interface consulta o serviço sem tentar reinstalá-lo se ele estiver ocupado. Durante um envio ao Drive, ela pode exibir apenas as cópias locais. Atualize o catálogo após a transferência.

**Segurança da rede.** O painel usa HTTP e aceita operações de escrita. Mantenha a porta 8083 restrita a dispositivos confiáveis. Nunca a exponha à internet. Proteja os arquivos de backup como dados pessoais.

## E se o Zelda estiver em outra pasta?

O local do executável e o local do save podem ser diferentes. Para jogos nativos, o serviço consulta as pastas de saves dos perfis do PS5. Para ports e recompilações, verifica uma lista de pastas conhecidas e as que você cadastrar.

Por exemplo, para o port de Tears of the Kingdom identificado como `PPSA99199`, estes são os casos mais comuns.

| Onde está o progresso | Como o SaveCloud reage |
| --- | --- |
| `/data/totk-ps5/saves` | Reconhece o layout padrão. |
| `/mnt/usb0/totk-ps5/saves` ou `/mnt/usb1/totk-ps5/saves` | Procura o mesmo layout nas portas USB de 0 a 7. |
| `/mnt/usb1/homebrew/PPSA99199/data/saves` | Reconhece também esse layout. |
| Outra pasta ou outro ID | Cadastre a pasta real e o ID exibido no seu console. |
| Dois destinos possíveis na restauração | Interrompe a operação para evitar escolher a cópia errada. |

Para cadastrar, abra **Adicionar outro port ou recomp**, informe nome, ID do aplicativo e caminho absoluto **apenas da pasta dos saves**. Use o ID real do seu port. Os caminhos aceitos ficam em `/data`, `/mnt/ext0`, `/mnt/ext1` ou `/mnt/usb0` a `/mnt/usb7`. Se trocar de instalação, registre novamente os caminhos personalizados. O cadastro de um layout novo não converte automaticamente um arquivo antigo.

Os padrões também incluem Super Mario Bros. Wonder, Donkey Kong Bananza, Ocarina of Time e Port World. Confira os [caminhos reconhecidos](service/src/savecloud_sources.c). Para propor outro port, informe o ID e a estrutura de pastas, sem anexar saves.

## Google Drive opcional

O serviço funciona localmente sem Google. Para usar a nuvem, cada pessoa configura sua própria integração.

1. No [Google Cloud](https://console.cloud.google.com/), crie ou selecione um projeto, habilite a API Google Drive e configure o consentimento OAuth. Se estiver em teste, adicione sua conta aos usuários de teste.
2. Crie um cliente do tipo **TVs e dispositivos com entrada limitada**. Guarde as credenciais fora do repositório.
3. Em **Configuração inicial do Google**, preencha Client ID e Client secret na sua rede confiável e salve. Clique em **Conectar Google Drive**, abra o link indicado e confirme o código na sua conta.
4. Ative **Enviar backups ao Google Drive**. Faça uma cópia de teste e verifique a pasta **PS5 SaveCloud** no Drive. Uma autorização expirada exige reconexão.

A permissão [drive.file](https://developers.google.com/identity/protocols/oauth2/limited-input-device) limita o acesso aos arquivos que o aplicativo cria ou recebe autorização para acessar. Preserve o mesmo projeto OAuth e a mesma conta para a recuperação. O console armazena a autorização em `/data/savecloud/google.json`. Nunca compartilhe esse arquivo, o diretório de configuração, tokens ou códigos de pareamento.

## Como restaurar

- Feche o jogo, faça uma cópia do estado atual e confira o perfil de destino. Após reinstalar o sistema, prepare o ambiente homebrew, instale o SaveCloud, reconecte o disco ou autorize o Drive e cadastre novamente os caminhos personalizados.
- Em **Restaurar saves**, selecione a origem, o jogo e a versão. Se a reinstalação criou um save vazio, escolha a versão anterior à reinstalação. Se o destino exigir um slot, crie-o no jogo e feche o jogo antes de tentar novamente.
- Confira o progresso dentro do jogo antes de descartar qualquer cópia. A restauração em outro perfil ou edição depende do jogo e dos metadados disponíveis. Nem todo formato é compatível.

A verificação de edições pode consultar o ID de título em ProsperoPatches ou OrbisPatches. Um nome parecido não comprova que dois formatos de save são intercambiáveis.

## Créditos e contribuição

O projeto aproveita o trabalho de [earthonion no Garlic SaveMgr](https://github.com/earthonion/garlic-savemgr) e no [Garlic Save Companion](https://github.com/earthonion/garlic-save-companion). Obrigado à comunidade que mantém essas ferramentas e o SDK homebrew.

Veja [compilação, dependências e licenças](BUILD.md). Ao abrir uma issue, informe versão, tipo de jogo, armazenamento e passos para reproduzir. Remova nomes de usuário, IDs de perfil, endereços IP e dados de autenticação.
