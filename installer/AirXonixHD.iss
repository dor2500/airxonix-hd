; AirXonix HD installer. Contains no file of the original game: it copies them from the AirXonix that is already on this PC.
#define Ver "1.3.0"
; For a private set-up file that needs no installed game, pass your own copy of it: ISCC /DGameDir="C:\path\to\AirXonix" AirXonixHD.iss. Do not share that file.
#ifdef GameDir
  #define Suffix "-full"
#else
  #define Suffix ""
#endif
#define OrigMD5 "7b1030cf6f1c7cf2519be1ca0d0fe99b"
[Setup]
AppId={{7C0B0B5E-0B0E-4C53-9A53-AE1F0E1D4A41}
AppName=AirXonix HD
AppVersion={#Ver}
AppPublisher=dor2500
AppPublisherURL=https://github.com/dor2500/airxonix-hd
DefaultDirName={localappdata}\Programs\AirXonix HD
DefaultGroupName=AirXonix HD
DisableProgramGroupPage=yes
DisableWelcomePage=no
PrivilegesRequired=lowest
WizardStyle=modern
WizardImageFile=large.bmp
WizardSmallImageFile=small.bmp
SetupIconFile=..\hd\ui\icon.ico
UninstallDisplayIcon={app}\hd\ui\icon.ico
OutputDir=..\out
OutputBaseFilename=AirXonix-HD-{#Ver}{#Suffix}-setup
Compression=lzma2/max
SolidCompression=yes
MinVersion=10.0
VersionInfoVersion={#Ver}
VersionInfoDescription=AirXonix HD setup
#ifdef GameDir
  #define Need1 "%n%nהמשחק המלא כלול. אין צורך בשום התקנה נוספת."
  #define Need2 "%n%nThe full game is included. Nothing else has to be installed."
#else
  #define Need1 "%n%nנדרש עותק מותקן של AirXonix 1.37."
  #define Need2 "%n%nAn installed copy of AirXonix 1.37 is required."
#endif
[Languages]
Name: "he"; MessagesFile: "compiler:Languages\Hebrew.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"
[Messages]
he.WelcomeLabel1=ברוכים הבאים!
he.WelcomeLabel2=כאן מתקינים את AirXonix HD, גרסה {#Ver}.%n%nגרפיקה חדשה עד 4K, מסך רחב מלא, עברית, דמויות, אויבים וכוחות חדשים.{#Need1}
en.WelcomeLabel2=This will install AirXonix HD {#Ver}.%n%nNew graphics up to 4K, true widescreen, new characters, enemies and power-ups.{#Need2}
[CustomMessages]
he.SrcTitle=המשחק המקורי
en.SrcTitle=The original game
he.SrcSub=איפה מותקן AirXonix במחשב?
en.SrcSub=Where is AirXonix installed on this PC?
he.SrcText=השדרוג עובד על העותק שלכם של AirXonix 1.37. קובצי המשחק יועתקו לתיקייה חדשה, וההתקנה המקורית לא תשתנה.
en.SrcText=The upgrade works on your own copy of AirXonix 1.37. Its files are copied to a new folder and your original installation is not changed.
he.NoGame=לא נמצא program.exe בתיקייה הזאת. בחרו את התיקייה שבה מותקן AirXonix.
en.NoGame=program.exe was not found in this folder. Choose the folder AirXonix is installed in.
he.BadGame=הגרסה של המשחק בתיקייה הזאת אינה נתמכת. השדרוג מתאים לגרסה 1.37 המלאה בלבד.
en.BadGame=This version of the game is not supported. The upgrade only fits the full version 1.37.
he.SameDir=יש להתקין לתיקייה אחרת, לא לתוך תיקיית המשחק המקורי.
en.SameDir=Please install to another folder, not into the original game folder.
he.DelSaves=למחוק גם את המשחקים השמורים, טבלת השיאים וההגדרות?
en.DelSaves=Also delete saved games, high scores and settings?
he.Play=הפעלת AirXonix HD
en.Play=Play AirXonix HD
[Tasks]
Name: desktopicon; Description: "{cm:CreateDesktopIcon}"
[Files]
#ifdef GameDir
Source: "{#GameDir}\*"; DestDir: "{app}"; Excludes: "unins*,*.dll,*.conf,\hd,*.log,initlog.txt,*.bin,*.ini"; Flags: recursesubdirs createallsubdirs ignoreversion
#else
Source: "{code:SrcDir}\*"; DestDir: "{app}"; Excludes: "unins*,*.dll,*.conf,hd,*.log,initlog.txt,*.bin,AirXonixHD.ini"; Flags: external recursesubdirs createallsubdirs ignoreversion
Source: "{code:SrcDir}\*.bin"; DestDir: "{app}"; Flags: external onlyifdoesntexist skipifsourcedoesntexist uninsneveruninstall
#endif
Source: "..\build\ddraw.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\hd\*"; DestDir: "{app}\hd"; Flags: recursesubdirs ignoreversion
[Icons]
Name: "{group}\AirXonix HD"; Filename: "{app}\program.exe"; WorkingDir: "{app}"; IconFilename: "{app}\hd\ui\icon.ico"
Name: "{group}\{cm:UninstallProgram,AirXonix HD}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\AirXonix HD"; Filename: "{app}\program.exe"; WorkingDir: "{app}"; IconFilename: "{app}\hd\ui\icon.ico"; Tasks: desktopicon
[Run]
Filename: "{app}\program.exe"; WorkingDir: "{app}"; Description: "{cm:Play}"; Flags: nowait postinstall skipifsilent
[UninstallDelete]
Type: files; Name: "{app}\hd_log.txt"
Type: files; Name: "{app}\initlog.txt"
#ifndef GameDir
[Code]
var Page: TInputDirWizardPage;
function Good(D: String): Boolean; begin Result := (D <> '') and FileExists(AddBackslash(D) + 'program.exe') and (GetMD5OfFile(AddBackslash(D) + 'program.exe') = '{#OrigMD5}'); end;
function FromReg(Root: Integer): String;
var K, U: String;
begin
  Result := ''; K := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\AirXonix_is1';
  if RegQueryStringValue(Root, K, 'UninstallString', U) then Result := ExtractFileDir(RemoveQuotes(U));
end;
function Guess: String;
var T: array of String; I: Integer;
begin
  SetArrayLength(T, 8); T[0] := ExpandConstant('{param:src|}'); T[1] := FromReg(HKLM32); T[2] := FromReg(HKCU); T[3] := ExpandConstant('{commonpf32}\AirXonix'); T[4] := ExpandConstant('{sd}\AirXonix'); T[5] := ExpandConstant('{sd}\Games\AirXonix'); T[6] := ExpandConstant('{src}'); T[7] := ExpandConstant('{localappdata}\Programs\AirXonix');
  Result := ''; for I := 0 to 7 do if Good(T[I]) then begin Result := T[I]; Exit; end;
end;
procedure InitializeWizard;
begin
  Page := CreateInputDirPage(wpWelcome, CustomMessage('SrcTitle'), CustomMessage('SrcSub'), CustomMessage('SrcText'), False, ''); Page.Add(''); Page.Values[0] := Guess;
end;
function SrcDir(P: String): String; begin Result := RemoveBackslashUnlessRoot(Page.Values[0]); end;
function NextButtonClick(Id: Integer): Boolean;
begin
  Result := True;
  if Id = Page.ID then begin
    if not FileExists(AddBackslash(Page.Values[0]) + 'program.exe') then begin SuppressibleMsgBox(CustomMessage('NoGame'), mbError, MB_OK, IDOK); Result := False; end
    else if not Good(Page.Values[0]) then begin SuppressibleMsgBox(CustomMessage('BadGame'), mbError, MB_OK, IDOK); Result := False; end;
  end else if Id = wpSelectDir then
    if CompareText(RemoveBackslashUnlessRoot(WizardDirValue), SrcDir('')) = 0 then begin SuppressibleMsgBox(CustomMessage('SameDir'), mbError, MB_OK, IDOK); Result := False; end;
end;
function PrepareToInstall(var R: Boolean): String;
begin Result := ''; if not Good(SrcDir('')) then Result := CustomMessage('NoGame'); end;
#else
[Code]
#endif
procedure CurUninstallStepChanged(S: TUninstallStep);
begin
  if S = usPostUninstall then begin
    if DirExists(ExpandConstant('{app}')) then if SuppressibleMsgBox(CustomMessage('DelSaves'), mbConfirmation, MB_YESNO, IDNO) = IDYES then begin
      DeleteFile(ExpandConstant('{app}\gameinf.bin')); DeleteFile(ExpandConstant('{app}\hscore.bin')); DeleteFile(ExpandConstant('{app}\setup.bin')); DeleteFile(ExpandConstant('{app}\AirXonixHD.ini')); RemoveDir(ExpandConstant('{app}'));
    end;
  end;
end;
