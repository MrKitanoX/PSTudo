; Instalador do PSTudo (Inno Setup 6).
; Gerado pelo build.bat da raiz: ISCC.exe installer\PSTudo.iss /DMyAppVersion=1.5.0
; Instala só para o usuário (sem pedir administrador) em %LOCALAPPDATA%\Programs\PSTudo;
; no diálogo dá para escolher "para todos os usuários".
; A atualização de dentro do app roda este instalador com /SILENT e ele abre o PSTudo de novo no fim.

#ifndef MyAppVersion
  #define MyAppVersion "1.0.0"
#endif
#define MyAppName "PSTudo"
#define MyAppExeName "PSTudo.exe"
#define MyAppPublisher "MrKitanoX"
#define MyAppURL "https://github.com/MrKitanoX/PSTudo"
#define SourceDir "..\dist\PSTudo"

[Setup]
AppId={{6B1F4E2A-93C7-4D58-A0E6-2F8C7B5D19A3}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}/issues
AppUpdatesURL={#MyAppURL}/releases
VersionInfoVersion={#MyAppVersion}
VersionInfoCompany={#MyAppPublisher}
VersionInfoCopyright=© 2026 {#MyAppPublisher}
AppCopyright=© 2026 {#MyAppPublisher}
DefaultDirName={autopf}\PSTudo
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir=..\dist
OutputBaseFilename=PSTudo-Setup-{#MyAppVersion}
SetupIconFile=..\assets\icon.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName}
LicenseFile=..\LICENSE
Compression=lzma2/ultra64
SolidCompression=yes
LZMAUseSeparateProcess=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
ShowLanguageDialog=no
CloseApplications=yes
RestartApplications=no
MinVersion=10.0

[Languages]
; o idioma segue o do Windows; nos outros, o primeiro da lista (inglês)
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[CustomMessages]
brazilianportuguese.DesktopIcon=Criar atalho na área de trabalho
brazilianportuguese.LaunchNow=Abrir o {#MyAppName} agora
brazilianportuguese.Options=Opções:
brazilianportuguese.RemoveData=Remover também as configurações, o registro, o ffmpeg e os backups (troféus e XPAD) guardados em %USERPROFILE%\PSTudo?%n%nOs backups de troféus servem para desfazer o que foi destravado.
english.DesktopIcon=Create a desktop shortcut
english.LaunchNow=Open {#MyAppName} now
english.Options=Options:
english.RemoveData=Also remove the settings, log, ffmpeg and backups (trophies and XPAD) stored in %USERPROFILE%\PSTudo?%n%nThe trophy backups are what lets you undo unlocked trophies.
spanish.DesktopIcon=Crear un acceso directo en el escritorio
spanish.LaunchNow=Abrir {#MyAppName} ahora
spanish.Options=Opciones:
spanish.RemoveData=¿Eliminar también la configuración, el registro, ffmpeg y las copias de seguridad (trofeos y XPAD) guardadas en %USERPROFILE%\PSTudo?%n%nLas copias de los trofeos sirven para deshacer lo desbloqueado.

[Tasks]
Name: "desktopicon"; Description: "{cm:DesktopIcon}"; GroupDescription: "{cm:Options}"

[InstallDelete]
; arquivos da versão anterior que não existem mais na nova
Type: filesandordirs; Name: "{app}\_internal"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchNow}"; Flags: nowait postinstall skipifsilent
; atualização pelo próprio app (instalador em /SILENT): abre o PSTudo de novo sozinho
Filename: "{app}\{#MyAppExeName}"; Flags: nowait; Check: WizardSilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}"

[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  DataDir: string;
begin
  if (CurUninstallStep = usPostUninstall) and not UninstallSilent then
  begin
    DataDir := ExpandConstant('{%USERPROFILE}\PSTudo');
    if DirExists(DataDir) then
      if MsgBox(CustomMessage('RemoveData'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
      begin
        DelTree(DataDir, True, True, True);
        DeleteFile(ExpandConstant('{%USERPROFILE}\.pstudo.json'));
      end;
  end;
end;
