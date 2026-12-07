# PS4 Gallery

Aplicativo homebrew que hospeda uma galeria HTTP no PS4. A galeria agrupa fotos PNG e JPEG e vídeos MP4 pelo ID do jogo. A página permite visualizar fotos, reproduzir vídeos e baixar os arquivos originais. Use o filtro Mídia para alternar entre os tipos. A busca percorre as subpastas de cada jogo e inclui fotos com nomes iguais em pastas distintas. O catálogo é montado na abertura do aplicativo. Reinicie o app para reler a pasta. O servidor fica no processo do aplicativo e usa a porta TCP 1234.

## Testar no WSL

Use G++ e GNU Make. O Node.js é usado pelo teste automatizado.

```bash
make host
demo=$(mktemp -d)
mkdir -p "$demo/photo/NPXS20001/CUSA00001/000" "$demo/video/NPXS20001/CUSA00001/000" "$demo/CUSA00002"
cp assets/icon0.png "$demo/photo/NPXS20001/CUSA00001/000/captura.png"
cp assets/icon0.png "$demo/CUSA00002/outra-captura.png"
# Para testar reprodução, copie um MP4 seu para "$demo/video/NPXS20001/CUSA00001/000".
./build/ps4gallery-host "$demo"
```

Abra `http://127.0.0.1:1234/` no navegador do PC. Use Ctrl+C para encerrar. O servidor de teste escuta apenas em loopback por padrão. Um IPv4 de escuta pode ser passado como segundo argumento.

`make test` verifica as rotas e os downloads com uma pasta temporária. Para incluir JPEG no teste, use `make test JPEG_FIXTURE=/caminho/captura.jpg`. Para testar com um MP4 real, acrescente `MP4_FIXTURE=/caminho/clipe.mp4`. Os testes precisam da porta 1234 livre.

## Gerar o PKG no WSL

A instalação local usa OpenOrbis v0.5.4, Clang e LLD 22.1.2 e OpenSSL 1.1 para o empacotador. O script procura as ferramentas em `~/.local/share/ps4gallery-toolchain`. A variável `PS4GALLERY_TOOLCHAIN_DIR` permite apontar para outra pasta que tenha as mesmas subpastas `openorbis`, `llvm` e `compat`.

```bash
bash tools/build-ps4-wsl.sh
bash tools/build-ps4-wsl.sh verify-pkg
sha256sum -c build/IV0000-BREW04504_00-PS4GALLERY000000.pkg.sha256
```

O pacote fica em `build/IV0000-BREW04504_00-PS4GALLERY000000.pkg`. Com Clang e LLD no PATH e uma instalação própria do SDK em `OO_PS4_TOOLCHAIN`, também é possível usar `make ps4`. O `PkgTool.Core` distribuído com o SDK precisa ter acesso ao OpenSSL 1.1 na hora de empacotar.

A tela usa o código gráfico e a fonte do exemplo [OpenOrbis Font](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/tree/v0.5.4/samples/font). A galeria web é incorporada ao executável. O servidor mede o tamanho pelo descritor aberto e confere a assinatura JPEG ou PNG para as prévias de fotos. Para MP4, atende requisições HTTP de intervalo único para reprodução, busca na linha do tempo e retomada do download. Os arquivos são enviados em blocos e o navegador decodifica os vídeos. Os downloads mantêm os bytes originais.

## Validar no console

A versão 1.08 procura fotos em `/user/av_contents` e `/av_contents`, com alternativa em `photo/NPXS20001`. A busca pelos MP4 usa `/user/av_contents/video` ou `/av_contents/video`, incluindo a alternativa `video/NPXS20001`. No PS4, o app abre as subpastas pelo caminho completo em modo somente leitura. A leitura usa as permissões do processo. Quando uma foto ou subpasta está bloqueada, a galeria ainda pode listar as capturas acessíveis. O endereço HTTP pode aparecer mesmo com erro de leitura. Nesse caso, abrir a página no navegador testa a rede, e o navegador informa que a pasta está indisponível.

1. Em um PS4 já preparado para instalar homebrew, instale o PKG e inicie o PS4 Gallery. Anote o firmware e o ambiente de homebrew usado.
2. Com fotos existentes de dois jogos, confira se a tela mostra a contagem e um endereço `http://IP-DO-PS4:1234`. Se aparecer erro de leitura ou uma contagem inesperada, registre a mensagem e o formato das subpastas que contêm as fotos.
3. Na mesma rede, abra o endereço no celular ou PC. Confira os grupos, abra uma foto, reproduza um MP4, avance na linha do tempo e baixe os dois originais. Feche o aplicativo no PS4 e confirme que uma nova requisição deixa de responder.

Se uma imagem chegar incompleta, abra `http://IP-DO-PS4:1234/api/transfer-error` com o app ainda aberto. Quando o servidor registra uma interrupção, a página mostra a operação que falhou e quantos bytes foram enviados.

No PC, a raiz simulada exercita o catálogo, a leitura de fotos e vídeos e o servidor HTTP. A instalação do PKG, o acesso do processo a `/user/av_contents`, a tela nativa e a conectividade pela rede do PS4 dependem do console.
