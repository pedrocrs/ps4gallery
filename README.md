# PS4 Gallery

Aplicativo homebrew para PS4 que permite ver, no navegador do celular ou do PC, as fotos e os vídeos capturados no console.

## Recursos

- Capturas agrupadas por jogo, com busca e filtro por tipo de mídia.
- Visualização de fotos PNG e JPEG.
- Reprodução de vídeos MP4, com avanço na linha do tempo.
- Download dos arquivos originais, sem recompressão.
- Abertura como mini app, sem precisar fechar o jogo em execução.
- Acesso às capturas em modo somente leitura.

## Como usar

1. Instale o PKG em um PS4 preparado para executar homebrew.
2. Inicie o PS4 Gallery. A tela mostra a quantidade de capturas e um endereço no formato `http://IP-DO-PS4:1234`.
3. Abra esse endereço em um navegador conectado à mesma rede.

A lista de capturas é montada na abertura do aplicativo. Para incluir capturas novas, feche e abra o app. A galeria fica disponível enquanto o aplicativo estiver em execução.

O servidor não pede senha: qualquer dispositivo da mesma rede pode acessar as capturas enquanto o app estiver aberto.

## Solução de problemas

- **O endereço não abre:** confira se o PS4 e o navegador estão na mesma rede e se o aplicativo continua aberto.
- **Erro de leitura ou capturas ausentes:** o app procura as mídias em `/user/av_contents` e `/av_contents`. A mensagem na tela indica a pasta que não pôde ser lida.
- **Arquivo incompleto:** com o app aberto, acesse `http://IP-DO-PS4:1234/api/transfer-error` para ver a última falha de transferência registrada.

## Compilar

Requisitos:

- [OpenOrbis PS4 Toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain)
- Clang e LLD
- GNU Make e Bash
- OpenSSL 1.1, usado pelo empacotador do SDK

Em um ambiente Linux, defina o caminho do SDK e gere o pacote:

```bash
export OO_PS4_TOOLCHAIN=/caminho/do/sdk
make ps4
make verify-pkg
```

O PKG e o arquivo com seu SHA-256 são criados na pasta `build`.

## Testar no computador

Os testes exercitam o catálogo e o servidor HTTP sem o console. Eles precisam de um compilador C++17 e do Node.js:

```bash
make test
```

Para incluir uma foto JPEG e um vídeo MP4 reais nos testes, informe os caminhos:

```bash
make test JPEG_FIXTURE=/caminho/foto.jpg MP4_FIXTURE=/caminho/video.mp4
```

## Créditos

A interface no console usa o código gráfico e a fonte Gontserrat distribuídos nos exemplos do OpenOrbis.

O escape de sandbox usa a libjbc, de [sleirsgoevy](https://github.com/sleirsgoevy/ps4-libjbc), a partir do fork de [bucanero](https://github.com/bucanero/ps4-libjbc). Veja `third_party/libjbc/README.md` para os créditos e as mudanças locais.
