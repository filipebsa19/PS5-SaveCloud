# Compilar o PS5 SaveCloud 0.5.0

Esta edição distribui o código adicional e as alterações para duas revisões específicas do Garlic. O preparo baixa os projetos públicos diretamente do GitHub. A pasta `local/` fica fora do controle de versão. Use um checkout novo em Linux ou WSL com sistema de arquivos Linux, sem pastas copiadas de um console.

> **O Prospero Manager precisa estar aberto e em execução no PS5 para a instalação e o início automático.** Deixe o autoloader habilitado após reiniciar o console. O SaveCloud pode ficar fechado.

## Requisitos

- Python 3.10+, Git, Bash, Make, Ninja, compiladores C/C++, Clang e LLD para o alvo PS5, além dos [pré-requisitos do Companion](https://github.com/earthonion/garlic-save-companion/tree/8eadbe82ff9a1bcb1e0f8efd9e3b327bf543de6a).
- [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) v0.50. O diretório de destino precisa ter os headers e bibliotecas homebrew de minizip, curl, libpsl, OpenSSL, zstd e zlib. Ajuste `PS5_HOMEBREW` se estiverem fora de `target/user/homebrew`.
- Para os testes no PC, instale os pacotes de desenvolvimento de minizip e zlib. Os testes usam arquivos fictícios em pastas temporárias.
- Para instalar o aplicativo completo, use um PS5 com ambiente homebrew compatível, Prospero Manager disponível na porta local 7070 e suporte a aplicativos em pasta. Reserve o ID `PPSA99370`. Não apague uma instalação existente para testar.

## 1. Preparar e testar

```bash
git clone https://github.com/filipebsa19/PS5-SaveCloud.git
cd PS5-SaveCloud
bash test.sh
python3 prepare.py
```

O script fixa as revisões, aplica as edições de linha de `edits/` na ordem inversa e acrescenta os arquivos de `service/` ou `app/`. Ele interrompe o preparo se a pasta de destino já existir.

## 2. Serviço com painel web

Ajuste os três caminhos para o seu ambiente. O diretório LLVM precisa conter `clang` e `ld.lld` com suporte ao alvo.

```bash
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
export PS5_HOMEBREW="$PS5_PAYLOAD_SDK/target/user/homebrew"
export PS5_LLVM_BIN=/opt/llvm/bin
python3 local/service/scripts/build_savecloud.py
```

O build baixa o pacote de autoridades certificadoras de curl.se e gera `local/service/build/ps5-savecloud.elf` e um manifesto. Para usar só o painel web, carregue esse ELF com um carregador compatível e [configure o serviço](README.md#primeira-configuração). A execução avulsa precisa ser repetida após reiniciar se você não configurar o carregamento automático.

## 3. Interface nativa e instalador

```bash
python3 prepare.py app
make -C local/app deps
PS5_CLANG=clang make -C local/app app
python3 package.py
bash test-installer.sh
```

O resultado é `local/dist/PS5-SaveCloud-Instalar.elf`. O empacotador usa a pasta da compilação local. Nunca substitua essa pasta por uma instalação pessoal. A interface usa os assets básicos do Companion. O instalador copia o serviço, solicita o registro no autoloader do Prospero Manager e habilita backups automáticos. A configuração do Google é feita depois pelo navegador.

Feche os jogos antes de executar o instalador. Confira o painel e faça uma cópia manual antes do primeiro teste de restauração. Mantenha uma cópia independente em outro dispositivo.

## Instalador separado

O comando `python3 package.py` gera tanto o instalador completo para uso local quanto `local/dist/PS5-SaveCloud-App.zip`. Você pode executar o ELF completo diretamente ou copiar esse ZIP sem extrair para `/data/PS5-SaveCloud-App.zip` no console e carregar [o instalador separado da release](https://github.com/filipebsa19/PS5-SaveCloud/releases/tag/v0.5.0). Use apenas o pacote que você compilou. O instalador verifica estrutura e integridade do ZIP, mas não autentica o autor. O ZIP de código-fonte do GitHub não contém os binários necessários.

Para reproduzir apenas o instalador público, defina as variáveis do SDK da seção 2 e rode `python3 package.py --installer-only`. Esse alvo usa os fontes do instalador e as bibliotecas do SDK sem incorporar o aplicativo ou o serviço.

## Atualizar uma instalação existente da 0.5.0

O instalador separado preserva uma instalação existente. Para atualizar a interface, use um checkout novo da branch `main` e compile o aplicativo com as etapas acima. Feche os jogos e o SaveCloud e aguarde o término das transferências. Guarde uma cópia do `eboot.bin` anterior fora da pasta do aplicativo. Substitua apenas `/data/homebrew/PPSA99370/eboot.bin` pelo arquivo `local/app/dist/PPSA99370/eboot.bin` da nova compilação. Confira a integridade da cópia antes de abrir o aplicativo.

O serviço de backup desta revisão não mudou. Se ele estiver ausente ou com zero bytes no Prospero, restaure o arquivo íntegro de `local/service/build/ps5-savecloud.elf` com o serviço parado. Não execute outra instância se ele já estiver ativo. Consulte [como testar o monitor](README.md#como-conferir-o-backup-automático).

## Verificar o instalador sem usar o console

Depois de gerar o pacote, `bash test-installer.sh` executa a instalação em uma pasta temporária com respostas simuladas do Prospero. O teste verifica a ausência do ZIP, a indisponibilidade do Manager, a configuração inválida, a instalação e a proteção de uma cópia existente. Ele não precisa de credenciais.

## Estado dos testes

O serviço, a interface e o empacotamento foram compilados em Linux com dependências locais previamente instaladas. Os testes locais cobrem detecção de fontes, fila de fechamento, troca de disco, conflitos de destino, preservação do progresso e reversão de falhas simuladas. A edição pública ainda precisa de validação em um console limpo com novas credenciais. A compilação não certifica a compatibilidade com todos os firmwares, perfis ou edições de jogo.

## Origens e licenças

- [Garlic SaveMgr, revisão c1b43cb](https://github.com/earthonion/garlic-savemgr/tree/c1b43cbd3ad7b1f89a974e521655ecb22051be91). A revisão não declara uma licença geral de redistribuição. Por isso este projeto fornece as alterações para aplicação local, sem uma cópia completa do serviço nem binários pré-compilados do Garlic.
- [Garlic Save Companion, revisão 8eadbe8](https://github.com/earthonion/garlic-save-companion/tree/8eadbe82ff9a1bcb1e0f8efd9e3b327bf543de6a). Veja a [GPL](app/LICENSE) e os [avisos de terceiros](app/THIRD_PARTY_NOTICES.md) da interface. A referência ao ELF Garlic no aviso original descreve o projeto de origem. O preparo do SaveCloud substitui esse arquivo pelo serviço compilado localmente.
- Respeite os termos dos projetos e bibliotecas de origem. Esta distribuição não concede direitos sobre o código de terceiros.
