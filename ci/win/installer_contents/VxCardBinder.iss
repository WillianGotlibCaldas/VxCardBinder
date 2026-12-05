; Instalador do VxCardBinder (Inno Setup 6).
; Gerado por create_installer.cmd, que passa VERSION e BUILD_NUMBER e monta
; a pasta app\ (VxCardBinder.exe, VxCardBinderUpdater.exe + Qt via
; windeployqt) e a pasta seed\ (catálogo e imagens de cada jogo) ao lado
; deste arquivo.
; Os dados do usuário (%APPDATA%\VxCardBinder e %LOCALAPPDATA%\VxCardBinder:
; coleção, decks e biblioteca de imagens) nunca são apagados pelo instalador.

#ifndef VERSION
  #define VERSION "0.0.0"
#endif
#ifndef BUILD_NUMBER
  #define BUILD_NUMBER "0"
#endif

[Setup]
; Identidade fixa do VxCardBinder: não trocar entre versões, é por ela que o
; Windows reconhece uma atualização em vez de um segundo programa
AppId={{6770BD48-B640-4C1D-98CC-0C4986E4B713}
AppName=VxCardBinder
AppVersion={#VERSION}.{#BUILD_NUMBER}
AppVerName=VxCardBinder {#VERSION}
AppPublisher=Willian Gotlib Caldas
AppPublisherURL=https://github.com/WillianGotlibCaldas/VxCardBinder
VersionInfoVersion={#VERSION}.{#BUILD_NUMBER}
VersionInfoDescription=Instalador do VxCardBinder
DefaultDirName={autopf}\VxCardBinder
DefaultGroupName=VxCardBinder
DisableProgramGroupPage=yes
OutputBaseFilename=VxCardBinder-v{#VERSION}.{#BUILD_NUMBER}-win64
LicenseFile=LICENSE.txt
SetupIconFile=VxCardBinder.ico
UninstallDisplayIcon={app}\VxCardBinder.exe
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; Arte da marca VxCardBinder: lateral nas páginas de boas-vindas e conclusão
; (164:314) e ícone no canto de cima; o Setup escolhe o tamanho pela escala
; da tela (100%, 150% e 250%)
WizardImageFile=images\WizardImage-202x386.png,images\WizardImage-336x643.png,images\WizardImage-534x1022.png
WizardSmallImageFile=images\WizardSmallImage-58.png,images\WizardSmallImage-116.png,images\WizardSmallImage-159.png
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "ptbr"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
ptbr.InstallingVCRedist=Instalando o Visual C++ Redistributable...
en.InstallingVCRedist=Installing the Visual C++ Redistributable...
ptbr.LaunchApp=Abrir o VxCardBinder
en.LaunchApp=Launch VxCardBinder

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "app\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
; Semente de cada jogo (seed\<jogo>, gerada pelo VxSeedBuilder): o catálogo é
; copiado para a pasta do usuário na primeira abertura; o pacote de imagens é
; lido daqui. As imagens já são WebP: comprimir de novo só deixaria o
; instalador mais lento de gerar e abrir.
Source: "seed\*.db"; DestDir: "{app}\seed"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "seed\*.pack"; DestDir: "{app}\seed"; Flags: ignoreversion recursesubdirs createallsubdirs nocompression
Source: "vc_redist.x64.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall

[Icons]
Name: "{autoprograms}\VxCardBinder"; Filename: "{app}\VxCardBinder.exe"
Name: "{autodesktop}\VxCardBinder"; Filename: "{app}\VxCardBinder.exe"; Tasks: desktopicon

[Run]
Filename: "{tmp}\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; StatusMsg: "{cm:InstallingVCRedist}"; Flags: waituntilterminated
Filename: "{app}\VxCardBinder.exe"; Description: "{cm:LaunchApp}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
; O atualizador pode estar na bandeja, segurando o exe e as DLLs
Filename: "{sys}\taskkill.exe"; Parameters: "/F /IM VxCardBinderUpdater.exe"; Flags: runhidden; RunOnceId: "StopUpdater"

[Code]
// Versão antiga instalada: desinstala em silêncio antes de copiar a nova,
// para não sobrar DLL ou plugin do Qt que saiu do pacote. Só mexe na pasta
// do programa; os dados do usuário ficam.
function UninstallString(): String;
var
  Key: String;
begin
  Key := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#SetupSetting("AppId")}_is1';
  Result := '';
  if not RegQueryStringValue(HKLM, Key, 'UninstallString', Result) then
    RegQueryStringValue(HKCU, Key, 'UninstallString', Result);
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Uninstaller: String;
  Code: Integer;
begin
  if CurStep = ssInstall then
  begin
    Uninstaller := RemoveQuotes(UninstallString());
    if (Uninstaller <> '') and FileExists(Uninstaller) then
      Exec(Uninstaller, '/VERYSILENT /NORESTART /SUPPRESSMSGBOXES', '', SW_HIDE,
           ewWaitUntilTerminated, Code);
  end;
end;
