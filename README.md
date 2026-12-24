# PS5 SaveCloud 1.0

**Feche o jogo. Guarde o progresso. Escolha de onde continuar.**

O PS5 SaveCloud reúne saves nativos de PS5 e PS4, ports e recompilações. Compare versões na TV ou pelo celular, veja quais cópias estão no console, no HD externo e no Google Drive e escolha de onde restaurar.

**[Baixar o instalador completo para PS5 (.elf)](https://github.com/filipebsa19/PS5-SaveCloud/releases/download/v1.0.0/PS5-SaveCloud-Instalar.elf)** · [Guia de uso](LEIA-ME-100.md) · [Compilação e créditos](BUILD.md)

## Instalação

1. Use um PS5 com ambiente homebrew compatível e suporte a aplicativos em pasta. Feche os jogos e abra o **Prospero Manager** na porta 7070.
2. Baixe apenas `PS5-SaveCloud-Instalar.elf` da [versão 1.0](https://github.com/filipebsa19/PS5-SaveCloud/releases/tag/v1.0.0). Carregue o arquivo pelo gerenciador de payloads. Ele inclui o aplicativo e o serviço em segundo plano.
3. Abra o SaveCloud e confira os destinos dos backups. Para usar o celular, habilite o acesso em Configurações e leia o QR Code na tela inicial. Use uma rede privada confiável e mantenha a porta 8083 fora da internet.

> O instalador é para instalação nova. Se já existe uma instalação, ele a preserva e sai. Mantenha uma cópia independente do progresso antes de qualquer mudança. Não apague suas pastas para forçar uma atualização.

## Como conferir o backup automático

Mantenha o **Prospero Manager em execução** com o autoloader habilitado após cada reinício. A interface do SaveCloud pode ficar fechada. Salve uma partida, feche o jogo normalmente e confira o histórico. Se o conteúdo continuar igual, o monitor evita criar outra versão. Alguns jogos alteram dados internos até ao abrir o menu.

## Como restaurar

Abra a Biblioteca, escolha o jogo e a data, alterne a origem com L1 e R1 e selecione **Restaurar**. Confira o perfil e o resultado da validação antes de confirmar. O aplicativo preserva uma cópia do estado anterior. A identificação de edições pode consultar ProsperoPatches e OrbisPatches. A recuperação entre perfis ou edições depende do formato do jogo e dos slots disponíveis.

## Como excluir cópias

No histórico, aperte **Options**. Use **X** para marcar ou desmarcar versões e **Quadrado** para escolher os locais. **Triângulo** abre a confirmação. **Círculo** cancela a seleção. Na Biblioteca, Options permite excluir todos os backups daquele jogo, incluindo as edições agrupadas. Confira os destinos antes de confirmar.

No console e no HD a exclusão é definitiva. No Drive os arquivos vão para a lixeira. O save em uso permanece no jogo.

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

Confira a pasta de saves antes de confiar no backup de um port. A descoberta automática não cobre todos os caminhos personalizados.

## Google Drive opcional

O serviço funciona localmente sem Google. Para usar a nuvem, cada pessoa configura sua própria integração.

1. No [Google Cloud](https://console.cloud.google.com/), crie ou selecione um projeto, habilite a API Google Drive e configure o consentimento OAuth. Se estiver em teste, adicione sua conta aos usuários de teste.
2. Crie um cliente do tipo **TVs e dispositivos com entrada limitada**. Guarde as credenciais fora do repositório.
3. Em **Configuração inicial do Google**, preencha Client ID e Client secret na sua rede confiável e salve. Clique em **Conectar Google Drive**, abra o link indicado e confirme o código na sua conta.
4. Ative **Enviar backups ao Google Drive**. Faça uma cópia de teste e verifique a pasta **PS5 SaveCloud** no Drive. Uma autorização expirada exige reconexão.

A permissão [drive.file](https://developers.google.com/identity/protocols/oauth2/limited-input-device) limita o acesso aos arquivos que o aplicativo cria ou recebe autorização para acessar. Preserve o mesmo projeto OAuth e a mesma conta para a recuperação. O console armazena a autorização em `/data/savecloud/google.json`. Nunca compartilhe esse arquivo, o diretório de configuração, tokens ou códigos de pareamento.

## Créditos e contribuição

O projeto aproveita o trabalho de [earthonion no Garlic SaveMgr](https://github.com/earthonion/garlic-savemgr) e no [Garlic Save Companion](https://github.com/earthonion/garlic-save-companion). Obrigado à comunidade que mantém essas ferramentas e o SDK homebrew.

Veja [compilação, dependências e licenças](BUILD.md). Ao abrir uma issue, informe versão, tipo de jogo, armazenamento e passos para reproduzir. Remova nomes de usuário, IDs de perfil, endereços IP e dados de autenticação.

Projeto independente, sem vínculo com a Sony ou o Google. Cada usuário configura sua própria conta e seus dispositivos.
