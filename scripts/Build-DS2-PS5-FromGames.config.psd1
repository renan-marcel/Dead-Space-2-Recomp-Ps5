# Configuracao do Build-DS2-PS5-FromGames.ps1.
# Cada chave e um parametro do script. Um parametro passado na linha de comando
# substitui o valor deste arquivo. Chaves vazias ('') usam o valor padrao do script.
@{
    # Pasta base da midia. Vazio nas chaves abaixo = usa os nomes padrao dentro dela.
    GamesDir      = 'C:\Users\Renan\Desktop\Dead Space 2\Games'

    # Pastas da midia. Vazias = derivadas de GamesDir:
    #   Disc1Dir   -> 'Dead Space 2 (PAL)(DVD1)'  (obrigatorio)
    #   Disc2Dir   -> 'Dead Space 2 (PAL)(DVD2)'  (opcional; sem ela o build usa so o Disco 1)
    #   UpdatesDir -> 'Updates'                   (obrigatorio, com as pastas "Title Update 2 - Media ID <ID>")
    #   DlcDir     -> 'DLC'                       (opcional)
    Disc1Dir      = ''
    Disc2Dir      = ''
    UpdatesDir    = ''
    DlcDir        = ''

    # Distribuicao WSL usada para compilar (Ubuntu 24.04 com as ferramentas instaladas).
    Distro        = 'Ubuntu-24.04'

    # Fork do ReXGlue para PS5 (branch prospero-platform).
    RexGlueSource = 'C:\Users\Renan\Desktop\Dead Space 2\rexglue-sdk-ps5'

    # Dependencias do PS5 (Payload SDK, PS5_Vulkan e RADV Release).
    PayloadSdk    = 'C:\Users\Renan\Desktop\Longshot\PS5_Longshot_Plus\.local\ps5-deps\ps5-payload-sdk'
    Ps5Vulkan     = 'C:\Users\Renan\Desktop\Longshot\PS5_Longshot_Plus\ps5\deps\PS5_Vulkan'
    RadvArchive   = ''

    # Processos paralelos do compilador.
    Jobs          = 12

    # Console PS5 (ftpsrv).
    Ps5Ip         = '192.168.1.177'
    Ps5FtpPort    = 2121
    Ps5TitleDir   = '/data/homebrew/PPSA99205'
    Ps5DataDir    = '/data/ds2'
}
