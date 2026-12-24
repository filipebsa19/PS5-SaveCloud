# PS5 SaveCloud 1.0.0

Guia de uso da versão 1.0. Consulte também a [instalação](README.md#instalação).

## Histórico e restauração

X abre o cartão de uma versão. L1 e R1 alternam a origem da restauração. Escolha Restaurar para iniciar a conferência automática e confirme a versão para substituir o progresso. As marcas de exclusão são independentes da origem da restauração. O perfil ativo é sugerido quando disponível. A seleção manual aparece quando há ambiguidade. A recuperação depende de uma edição compatível e dos recursos disponíveis para o perfil de destino.

Com o monitor ativo e sem jogo aberto, o serviço consulta os códigos de jogos nativos nos catálogos públicos ProsperoPatches e OrbisPatches. As consultas bem-sucedidas são renovadas após 24 horas, e as falhas são tentadas novamente após 15 minutos enquanto o serviço está em execução. A cada ciclo o monitor lê até 16 MiB por vez de um arquivo de backup do console ou HD configurado. A verificação da estrutura básica e dos dados do ZIP é renovada após 24 horas ou reinício. No Drive a integridade é conferida no envio e na transferência para o PS5. A compatibilidade específica do perfil e da edição é testada ao escolher Restaurar. Nenhuma consulta online autoriza restauração.

Para a mesma versão o aplicativo prefere o console, depois o HD e por último o Drive. A seleção manual também permite marcar pontos antigos com o rótulo de protegido. Não é necessário proteger uma versão antes de restaurar.

O monitor compara o conteúdo dos arquivos do jogo e os perfis com o último backup disponível. Se forem iguais, evita uma cópia automática. Se não puder confirmar a igualdade, mantém o backup. Um jogo que escreve configurações ou contadores dentro dos dados da partida pode gerar outra versão mesmo sem avanço. Em Ghost of Yōtei (PPSA26344), se o perfil tem arquivos de partida, uma alteração isolada no conteúdo de memory.dat não cria outra versão automática. O arquivo continua nas cópias completas. Backups manuais continuam disponíveis.

## Acesso pelo celular

O QR Code e o endereço exibido logo abaixo dele na tela inicial acompanham o IP automaticamente enquanto o acesso está ativo. Para mudar permissões, abra Configurações → Acessar pelo celular no PS5. Um console novo começa com o acesso desligado. O monitor continua funcionando com a interface fechada. O acesso web usa a porta 8083. Use apenas uma rede privada confiável e não encaminhe essa porta para a internet.

- Aberto permite que qualquer pessoa da rede consulte os backups, crie cópias e restaure saves. A conexão aberta usa HTTP. A exclusão exige que o responsável habilite essa permissão no PS5.
- Para usar senha, escolha Criar ou trocar conta e leia o QR Code. Confira o certificado local HTTPS com a identificação exibida na TV. Use o código de oito dígitos da TV em até cinco minutos, escolha o usuário e uma senha exclusiva de pelo menos 10 caracteres. Nos demais celulares, entre com esse usuário e senha. Uma conta compartilhada por console, até oito sessões de uma hora. Trocar a conta ou as permissões encerra as sessões. O QR Code contém somente o endereço.
- Permitir exclusão muda o acesso para todos os celulares. Desligar a exclusão mantém a restauração com confirmação. Desligar acesso bloqueia o painel pela rede. As funções administrativas da API anterior ficam restritas ao próprio PS5.
- O certificado e a conta ficam no console. Depois de formatar, configure o acesso novamente. O navegador pode exibir aviso de certificado próprio. Confira o endereço e a impressão digital antes de informar dados.
- No celular, escolha o jogo e a versão. Marque os locais desejados e revise as cópias antes de excluir. Em backups sem imagem, a prévia pode não estar disponível.

## Controle do PS5

Na Biblioteca, escolha o jogo e pressione X na cópia desejada. Escolha a origem e selecione Restaurar para conferir a compatibilidade. Confirme para substituir o progresso. Se houver mais de um perfil, escolha o correto. Não é preciso proteger um save para restaurar. Um arquivo de segurança anterior à troca permanece separado.

Marque com X os locais que quer excluir. Volte ao histórico para marcar outras versões do mesmo jogo. No histórico, Options abre a seleção manual. X marca ou desmarca todos os locais da versão. Quadrado permite escolher locais individuais. Triângulo abre a confirmação de exclusão. Círculo sai da seleção. Na Biblioteca do PS5 destaque o jogo e pressione Options. No celular use Excluir ao lado do jogo. A exclusão total inclui pontos protegidos e cópias pré-restauração de todas as edições reunidas naquele jogo. O save ativo fica intacto. Excluir pede confirmação. No console e no HD a exclusão é definitiva. No Google Drive a cópia vai para a lixeira e continua ocupando espaço até ser removida definitivamente.

O painel compara jogo, nome do arquivo e tamanho com o catálogo do Drive. Sem o HD selecionado, com Drive direto ativo, os novos backups comuns ficam só no Drive após verificação. Sem conexão, a fila local conserva os envios pendentes. Reabra a Biblioteca após atualizar o catálogo para consultar novas cópias.

O instalador completo inclui o aplicativo e o serviço. A instalação em um console novo exige o Prospero Manager em execução na porta 7070. Ele gerencia a própria atualização pelo canal oficial. O instalador pede a verificação automática e registra o serviço no autoloader. A autorização do Google continua pessoal. Depois de formatar, confira o usuário, o HD e a conta antes de restaurar.

A biblioteca reúne as edições identificadas pelo nome do jogo e pela plataforma. Os arquivos preservam a identidade original para validar o destino antes da restauração. Jogos sem identificação ficam separados. O catálogo local abre sem aguardar o Drive. Para listar a nuvem entre em Google Drive e atualize as cópias. Os envios automáticos não dependem de abrir a interface. O serviço tenta obter nomes de títulos desconhecidos em catálogos públicos pelo código do jogo durante a ociosidade. Uma correspondência de nome não autoriza converter dados entre edições.



Na verificação de compatibilidade Círculo permite voltar ao menu enquanto a consulta termina. A confirmação de restauração é separada. O tempo de preparação varia com o tamanho. Em Configurações > Música de fundo use X para alternar o som.

A Biblioteca ordena as cópias por data de backup. O painel exibe somente imagens existentes no arquivo ou dados da missão. Use esquerda e direita para ver outros slots. Uma foto de slot não representa necessariamente o último local. Excluir ou restaurar atua sobre a cópia completa. Para cópias do Drive a prévia depende de uma cópia local de mesmo nome, jogo e tamanho.
