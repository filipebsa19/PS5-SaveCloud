# Compilar o PS5 SaveCloud 1.0.0

Esta edição distribui o código adicional e as alterações para duas revisões específicas do Garlic. O preparo baixa os projetos públicos diretamente do GitHub. A pasta `local/` fica fora do controle de versão. Use um checkout novo em Linux ou WSL com sistema de arquivos Linux, sem pastas copiadas de um console.

> **O Prospero Manager precisa estar aberto e em execução no PS5 para a instalação e o início automático.** Deixe o autoloader habilitado após reiniciar o console. O SaveCloud pode ficar fechado.

## Requisitos

- Python 3.10+, Git, Bash, Make, Ninja, compiladores C/C++, Clang e LLD para o alvo PS5, além dos [pré-requisitos do Companion](https://github.com/earthonion/garlic-save-companion/tree/8eadbe82ff9a1bcb1e0f8efd9e3b327bf543de6a).
- [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) v0.50. O diretório de destino precisa ter os headers e bibliotecas homebrew de minizip, curl, libpsl, OpenSSL, zstd e zlib. Ajuste `PS5_HOMEBREW` se estiverem fora de `target/user/homebrew`.
- Para os testes no PC, instale também os headers do OpenSSL. Em seguida, instale os pacotes de desenvolvimento de minizip e zlib. Os testes usam arquivos fictícios em pastas temporárias.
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

O build baixa o pacote de autoridades certificadoras de curl.se e gera `local/service/build/ps5-savecloud.elf` e um manifesto. O acesso pelo celular é habilitado nas configurações da interface nativa. A execução avulsa precisa ser repetida após reiniciar se você não configurar o carregamento automático.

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

## Distribuição

O instalador completo contém o ZIP da aplicação. A opção `--installer-only` gera um carregador separado que exige um pacote externo e não corresponde ao ELF completo da versão 1.0. O instalador não sobrescreve uma instalação existente.

## Verificar o instalador sem usar o console

Depois de gerar o pacote, `bash test-installer.sh` executa a instalação em uma pasta temporária com respostas simuladas do Prospero. O teste verifica a ausência do ZIP, a indisponibilidade do Manager, a configuração inválida, a instalação e a proteção de uma cópia existente. Ele não precisa de credenciais.

## Estado dos testes

O serviço, a interface e o empacotamento foram compilados em Linux com dependências locais previamente instaladas. Os testes locais cobrem detecção de fontes, fila de fechamento, troca de disco, conflitos de destino, preservação do progresso e reversão de falhas simuladas. A edição pública ainda precisa de validação em um console limpo com novas credenciais. A compilação não certifica a compatibilidade com todos os firmwares, perfis ou edições de jogo.

## Origens e licenças

- [Garlic SaveMgr, revisão c1b43cb](https://github.com/earthonion/garlic-savemgr/tree/c1b43cbd3ad7b1f89a974e521655ecb22051be91). O preparo usa a revisão indicada para reproduzir a base das alterações. Veja a [licença GPL-3.0 publicada pelo projeto de origem](https://github.com/earthonion/garlic-savemgr/blob/29dfeeeeeee4f04c4e2382793eab09bbccfd9987/LICENSE).
- [Garlic Save Companion, revisão 8eadbe8](https://github.com/earthonion/garlic-save-companion/tree/8eadbe82ff9a1bcb1e0f8efd9e3b327bf543de6a). Veja a [GPL](app/LICENSE) e os [avisos de terceiros](app/THIRD_PARTY_NOTICES.md) da interface. A referência ao ELF Garlic no aviso original descreve o projeto de origem. O preparo do SaveCloud substitui esse arquivo pelo serviço compilado localmente.
- Respeite os termos dos projetos e bibliotecas de origem. Esta distribuição não concede direitos sobre o código de terceiros.
