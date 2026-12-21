[Messages]
SetupAppTitle=LumiRelay 光跃 安装程序
SetupWindowTitle=LumiRelay 光跃 安装程序
ButtonNext=下一步
ButtonBack=返回
ButtonInstall=开始安装
ButtonFinish=完成
ButtonCancel=取消
ExitSetupTitle=退出安装
ExitSetupMessage=安装尚未完成，确定退出吗？

[Code]
const
#ifdef HostSourceDir
  RoleName = '被控端';
  Picture = 'host';
#else
  RoleName = '主控端';
  Picture = 'client';
#endif

var
  Paper, Ink, Muted, Blue, Soft, Rule, EditPaper, FocusBlue: Integer;
  Frame, LocationView, ProgressView, DoneView, Meter, Fill, Primary, Secondary, ChangeFolder: TPanel;
  Heading, Subtitle, StageLabel, Percentage, StepNote, DoneHint: TNewStaticText;
  PrimaryKey, SecondaryKey, FolderKey: TNewButton;
  ArtFile: String;
#ifdef HostSourceDir
  ConnectionView: TPanel;
  StartupLabel: TNewStaticText;
#endif

function RoundRectRegion(X1,Y1,X2,Y2,W,H: Integer): Integer;
  external 'CreateRoundRectRgn@gdi32.dll stdcall';
function ApplyRegion(HWnd, Region: Integer; Redraw: Boolean): Integer;
  external 'SetWindowRgn@user32.dll stdcall';

procedure Palette;
var Light: Cardinal;
begin
  Light := 1;
  RegQueryDWordValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Themes\Personalize',
      'AppsUseLightTheme', Light);
  if Light = 0 then begin
    Paper := $00242120; Ink := $00F7F5F5; Muted := $00CCC6C4;
    Blue := $00D66800; FocusBlue := $00B45500; Soft := $003F3B38;
    Rule := $004B4744; EditPaper := $00333230;
    ArtFile := Picture + '-dark.bmp';
  end else begin
    Paper := $00FFFFFF; Ink := $001F1D1D; Muted := $00564D49;
    Blue := $00CC6200; FocusBlue := $00A44B00; Soft := $00F5F0EE;
    Rule := $00E9E2DF; EditPaper := Paper;
    ArtFile := Picture + '.bmp';
  end;
end;

procedure RoundBox(P: TPanel; Radius: Integer);
begin
  ApplyRegion(P.Handle, RoundRectRegion(0,0,P.Width+1,P.Height+1,ScaleX(Radius*2),ScaleY(Radius*2)), True);
end;

function Box(Parent: TWinControl; X, Y, W, H, Background: Integer): TPanel;
begin
  Result := TPanel.Create(WizardForm);
  Result.Parent := Parent;
  Result.BevelOuter := bvNone;
  Result.ParentBackground := False;
  Result.Color := Background;
  Result.SetBounds(ScaleX(X), ScaleY(Y), ScaleX(W), ScaleY(H));
end;

function LabelAt(Parent: TWinControl; X, Y, W, H, Size, InkColor: Integer;
  Bold: Boolean; Value: String): TNewStaticText;
begin
  Result := TNewStaticText.Create(WizardForm);
  Result.Parent := Parent;
  Result.AutoSize := False;
  Result.SetBounds(ScaleX(X), ScaleY(Y), ScaleX(W), ScaleY(H));
  Result.Font.Name := 'Microsoft YaHei UI';
  Result.Font.Size := Size;
  Result.Font.Color := InkColor;
  if Bold then Result.Font.Style := [fsBold];
  Result.WordWrap := True;
  Result.Caption := Value;
end;

procedure ForwardClick(Sender: TObject);
begin
  if WizardForm.NextButton.Enabled then WizardForm.NextButton.OnClick(WizardForm.NextButton);
end;

procedure ReturnClick(Sender: TObject);
begin
  if WizardForm.BackButton.Visible and WizardForm.BackButton.Enabled then
    WizardForm.BackButton.OnClick(WizardForm.BackButton)
  else if WizardForm.CancelButton.Enabled then
    WizardForm.CancelButton.OnClick(WizardForm.CancelButton);
end;

procedure FolderClick(Sender: TObject);
var Folder: String;
begin
  Folder := WizardForm.DirEdit.Text;
  if BrowseForFolder('选择 LumiRelay 光跃 ' + RoleName + '安装目录', Folder, True) then
    WizardForm.DirEdit.Text := Folder;
end;

procedure KeyFocus(Sender: TObject);
begin
  if Sender = PrimaryKey then Primary.Color := FocusBlue;
  if Sender = SecondaryKey then begin Secondary.Color := Blue; Secondary.Font.Color := clWhite; end;
  if Sender = FolderKey then begin ChangeFolder.Color := Blue; ChangeFolder.Font.Color := clWhite; end;
end;

procedure KeyBlur(Sender: TObject);
begin
  if Sender = PrimaryKey then Primary.Color := Blue;
  if Sender = SecondaryKey then begin Secondary.Color := Soft; Secondary.Font.Color := Ink; end;
  if Sender = FolderKey then begin ChangeFolder.Color := Soft; ChangeFolder.Font.Color := Ink; end;
end;

{ A native button owns Tab, Space, accessibility and keyboard focus. The
  rounded face shares its click handler and mirrors the focus state. }
function ActionBox(Parent: TWinControl; X,Y,W,H,Background,TextColor: Integer;
  Text: String; Callback: TNotifyEvent; var Key: TNewButton): TPanel;
begin
  Key := TNewButton.Create(WizardForm);
  Key.Parent := Parent;
  Key.SetBounds(ScaleX(X+5),ScaleY(Y+4),ScaleX(W-10),ScaleY(H-8));
  Key.Caption := Text;
  Key.OnClick := Callback;
  Key.OnEnter := @KeyFocus;
  Key.OnExit := @KeyBlur;
  Result := Box(Parent,X,Y,W,H,Background);
  RoundBox(Result,10);
  Result.Caption := Text;
  Result.Font.Name := 'Microsoft YaHei UI';
  Result.Font.Size := 10;
  Result.Font.Style := [fsBold];
  Result.Font.Color := TextColor;
  Result.Cursor := crHand;
  Result.OnClick := Callback;
  Result.BringToFront;
end;

#ifdef HostSourceDir
procedure ToggleStartup(Sender: TObject);
begin
  StartCheck.Checked := not StartCheck.Checked;
end;
#endif

procedure BuildLayout;
var Art: TBitmapImage; I: Integer;
begin
  Palette;
  WizardForm.BorderStyle := bsSingle;
  WizardForm.ClientWidth := ScaleX(656);
  WizardForm.ClientHeight := ScaleY(512);
  WizardForm.Position := poScreenCenter;
  Frame := Box(WizardForm,0,0,656,512,Paper);
  ExtractTemporaryFile(ArtFile);
  Art := TBitmapImage.Create(WizardForm);
  Art.Parent := Frame;
  Art.SetBounds(ScaleX(174),ScaleY(6),ScaleX(308),ScaleY(160));
  Art.Stretch := True;
  Art.Bitmap.LoadFromFile(ExpandConstant('{tmp}\') + ArtFile);
  Heading := LabelAt(Frame,20,166,616,43,19,Ink,True,'');
  Heading.Alignment := taCenter;
  Subtitle := LabelAt(Frame,32,213,592,40,10,Muted,False,'');
  Subtitle.Alignment := taCenter;
  LocationView := Box(Frame,52,261,552,161,Paper);
  LabelAt(LocationView,0,2,540,23,10,Ink,True,'安装位置');
  WizardForm.DirEdit.Parent := LocationView;
  WizardForm.DirEdit.Font.Name := 'Microsoft YaHei UI';
  WizardForm.DirEdit.Font.Size := 11;
  WizardForm.DirEdit.Font.Color := Ink;
  WizardForm.DirEdit.Color := EditPaper;
  WizardForm.DirEdit.SetBounds(0,ScaleY(36),ScaleX(445),ScaleY(32));
  ChangeFolder := ActionBox(LocationView,460,31,92,38,Soft,Ink,'更改…',@FolderClick,FolderKey);
#ifdef HostSourceDir
  LabelAt(LocationView,0,92,548,60,10,Muted,False,'安装 Sunshine 和串流服务。升级时会保留端口、口令和配对记录。');
  ConnectionView := Box(Frame,52,249,552,184,Paper);
  LabelAt(ConnectionView,0,0,255,22,10,Ink,True,'TCP 端口');
  LabelAt(ConnectionView,286,0,255,22,10,Ink,True,'UDP 端口');
  LabelAt(ConnectionView,0,69,540,22,10,Ink,True,'隧道口令');
  for I := 0 to 2 do begin
    PortPage.Edits[I].Parent := ConnectionView;
    PortPage.Edits[I].Font.Name := 'Microsoft YaHei UI';
    PortPage.Edits[I].Font.Size := 11;
    PortPage.Edits[I].Font.Color := Ink;
    PortPage.Edits[I].Color := EditPaper;
  end;
  PortPage.Edits[0].SetBounds(0,ScaleY(27),ScaleX(266),ScaleY(29));
  PortPage.Edits[1].SetBounds(ScaleX(286),ScaleY(27),ScaleX(266),ScaleY(29));
  PortPage.Edits[2].SetBounds(0,ScaleY(96),ScaleX(552),ScaleY(29));
  StartCheck.Parent := ConnectionView;
  StartCheck.Font.Name := 'Microsoft YaHei UI';
  StartCheck.Font.Color := Ink;
  StartCheck.Font.Size := 10;
  StartCheck.Caption := '安装后启动 Sunshine 和串流服务';
  StartCheck.SetBounds(0,ScaleY(140),ScaleX(17),ScaleY(28));
  StartupLabel := LabelAt(ConnectionView,23,144,520,27,10,Ink,False,StartCheck.Caption);
  StartupLabel.Cursor := crHand;
  StartupLabel.OnClick := @ToggleStartup;
#else
  LabelAt(LocationView,0,92,548,60,10,Muted,False,'支持打开光跃邀请链接。升级时会保留设备列表和画质偏好。');
#endif
  ProgressView := Box(Frame,52,265,552,148,Paper);
  Percentage := LabelAt(ProgressView,0,0,552,54,24,Ink,True,'0%');
  Percentage.Alignment := taCenter;
  Meter := Box(ProgressView,0,70,552,8,Soft);
  RoundBox(Meter,4);
  Fill := Box(Meter,0,0,0,8,Blue);
  StepNote := LabelAt(ProgressView,0,100,552,46,10,Muted,False,'正在准备文件…');
  StepNote.Alignment := taCenter;
  DoneView := Box(Frame,52,264,552,151,Paper);
  DoneHint := LabelAt(DoneView,4,8,544,68,11,Ink,False,'');
  DoneHint.Alignment := taCenter;
  WizardForm.RunList.Parent := DoneView;
  WizardForm.RunList.Color := Paper;
  WizardForm.RunList.Font.Name := 'Microsoft YaHei UI';
  WizardForm.RunList.Font.Size := 10;
  WizardForm.RunList.Font.Color := Ink;
  WizardForm.RunList.SetBounds(ScaleX(92),ScaleY(88),ScaleX(410),ScaleY(46));
  Box(Frame,0,436,656,1,Rule);
  StageLabel := LabelAt(Frame,33,462,306,32,10,Muted,False,'');
  Secondary := ActionBox(Frame,374,454,100,40,Soft,Ink,'取消',@ReturnClick,SecondaryKey);
  Primary := ActionBox(Frame,486,454,138,40,Blue,clWhite,'安装',@ForwardClick,PrimaryKey);
end;

#ifdef HostSourceDir
function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := PageID = AdvPage.ID;
end;
#endif

<event('CurPageChanged')>
procedure SwitchLayout(PageID: Integer);
var IsConnection: Boolean;
begin
  if WizardSilent then exit;
  if Frame = nil then BuildLayout;
  IsConnection := False;
#ifdef HostSourceDir
  IsConnection := PageID = PortPage.ID;
  ConnectionView.Visible := IsConnection;
#endif
  Frame.Visible := (PageID = wpSelectDir) or IsConnection or
    (PageID = wpInstalling) or (PageID = wpFinished);
  if not Frame.Visible then exit;
  Frame.BringToFront;
  LocationView.Visible := PageID = wpSelectDir;
  ProgressView.Visible := PageID = wpInstalling;
  DoneView.Visible := PageID = wpFinished;
  Primary.Visible := PageID <> wpInstalling;
  Secondary.Visible := (PageID = wpSelectDir) or IsConnection;
  SecondaryKey.Visible := Secondary.Visible;
  PrimaryKey.Visible := Primary.Visible;
  Secondary.Caption := '取消';
  Primary.Caption := '开始安装';
  if PageID = wpSelectDir then begin
    StageLabel.Caption := 'LumiRelay 光跃  {#SetupSetting("AppVersion")}   ·   Windows x64';
    Heading.Caption := '安装 LumiRelay ' + RoleName;
#ifdef HostSourceDir
    Primary.Caption := '下一步';
    Subtitle.Caption := '在运行游戏的电脑上安装，生成邀请后即可从其他设备连接。';
#else
    Subtitle.Caption := '在这台电脑上接收画面，通过邀请链接连接你的游戏主机。';
#endif
  end;
#ifdef HostSourceDir
  if IsConnection then begin
    StageLabel.Caption := '被控端   ·   连接设置';
    Heading.Caption := '设置串流隧道';
    Secondary.Caption := '返回';
    if PortPage.Edits[0].Enabled then
      Subtitle.Caption := '已生成随机口令。一般可以直接使用默认设置。'
    else
      Subtitle.Caption := '已找到原有配置。升级将保留这些设置，可稍后在被控端修改。';
  end;
#endif
  if PageID = wpInstalling then begin
    StageLabel.Caption := 'LumiRelay 光跃   ·   正在安装';
    Heading.Caption := '正在安装' + RoleName;
    Subtitle.Caption := '请稍候，安装完成后可直接打开 LumiRelay 光跃。';
  end;
  if PageID = wpFinished then begin
    StageLabel.Caption := 'LumiRelay 光跃  {#SetupSetting("AppVersion")}';
    Heading.Caption := RoleName + '已就绪';
    Primary.Caption := '完成';
    Subtitle.Caption := 'LumiRelay 光跃 已安装到这台电脑。';
#ifdef HostSourceDir
    DoneHint.Caption := '在控制台中选择「自动检测网络」，按提示生成邀请链接，发给你信任的主控端。';
    if not InstallOk then begin
      Heading.Caption := '安装未完成';
      Subtitle.Caption := '被控端配置失败，请查看安装日志。';
      DoneHint.Caption := ExpandConstant('{app}\install.log');
    end;
#else
    DoneHint.Caption := '在「我的设备」中导入被控端发来的邀请链接。添加成功后，选择设备即可连接。';
#endif
    WizardForm.RunList.SetBounds(ScaleX(92),ScaleY(88),ScaleX(410),ScaleY(46));
  end;
  PrimaryKey.Caption := Primary.Caption;
  SecondaryKey.Caption := Secondary.Caption;
  if Primary.Visible then Primary.BringToFront;
  if Secondary.Visible then Secondary.BringToFront;
end;

procedure CurInstallProgressChanged(CurProgress, MaxProgress: Integer);
var Percent: Integer;
begin
  if (MaxProgress <= 0) or (Fill = nil) then exit;
  Percent := Round(100.0 * CurProgress / MaxProgress);
  if Percent > 100 then Percent := 100;
  Fill.Width := Round(Meter.Width * (Percent / 100.0));
  Percentage.Caption := IntToStr(Percent) + '%';
  if Percent < 100 then StepNote.Caption := '正在展开应用和运行库…'
  else StepNote.Caption := '文件已展开，正在完成本机配置…';
end;
