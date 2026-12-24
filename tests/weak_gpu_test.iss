; weak_gpu_test.iss: the checks for installer/weak_gpu.iss, a stand-in setup that installs nothing. Compile it with Inno Setup 6
; (ISCC /O<folder> weak_gpu_test.iss) and run weak_gpu_test.exe /VERYSILENT [/TEMPLATE=<a game's installer\settings_template.toml>]:
; InitializeSetup writes one line per check to result.txt next to the program, "0 wrong" at the end, and stops the setup.
[Setup]
AppName=WeakGpuTest
AppVersion=1
DefaultDirName={tmp}\WeakGpuTest
OutputBaseFilename=weak_gpu_test
PrivilegesRequired=lowest
Uninstallable=no
CreateAppDir=no

[Code]
#include "..\installer\weak_gpu.iss"

var
  Text: String;
  Wrong: Integer;

procedure Line(Ok: Boolean; What: String);
begin
  if Ok then Text := Text + 'ok     ' else begin
    Text := Text + 'WRONG  ';
    Wrong := Wrong + 1;
  end;
  Text := Text + What + #13#10;
end;

// Expected: 0 not a card, 1 weak at 2x, 2 strong enough. Slow: gets "Fastest" instead of "Performance" at 1x.
procedure Card(Name: String; Expected: Integer; Slow: Boolean);
begin
  Line((WeakGpuClass(Name) = Expected) and ((Expected = 0) or (SlowIntegratedGpu(Name) = Slow)),
       IntToStr(WeakGpuClass(Name)) + '  ' + Name);
end;

procedure Pictures(What: String; Contents: String);
var
  Got: String;
begin
  Got := PerformancePictureText(Contents);
  Line((Pos(#10 + 'scene_size = ""' + #13#10 + 'resolution_scale = 1 ', Got) > 0) and (Pos(#10 + 'present_effect = "fsr"', Got) > 0),
       What + ': Performance');
  Got := FastestPictureText(Contents, '960x544');
  Line((Pos(#10 + 'scene_size = "960x544"' + #13#10 + 'resolution_scale = 1 ', Got) > 0) and
       (Pos(#10 + 'present_effect = "bilinear"', Got) > 0) and (Pos('present_effect = "fsr"', Got) = 0), What + ': Fastest');
  Line(FastestPicture(Contents, '960x544', 2) = Contents, What + ': 2x stays as it is');
  Line(Pos(#10 + 'scene_size = "', FastestPicture(Contents, '960x544', 1)) > 0, What + ': 1x on this PC has a scene size');
end;

function InitializeSetup: Boolean;
var
  Template: AnsiString;
  Contents: String;
begin
  Text := '';
  Wrong := 0;

  // Intel: inside the processor. The first seven names are from players' logs.
  Card('Intel(R) Arc(TM) Graphics', 1, False);
  Card('Intel(R) Arc(TM) 140V GPU (16GB)', 1, False);
  Card('Intel(R) Iris(R) Xe Graphics', 1, True);
  Card('Intel(R) UHD Graphics', 1, True);
  Card('Intel(R) UHD Graphics 620', 1, True);
  Card('Intel(R) HD Graphics 520', 1, True);
  Card('Intel(R) Graphics', 1, True);
  Card('Intel(R) Arc(TM) 130V GPU (8GB)', 1, False);
  Card('Intel(R) Arc(TM) 140T GPU (16GB)', 1, False);
  Card('Intel(R) Arc(TM) B390 GPU', 1, False);
  // Arc cards: the laptops' and the small ones, then the desktop's.
  Card('Intel(R) Arc(TM) A370M Graphics', 1, False);
  Card('Intel(R) Arc(TM) A770M Graphics', 1, False);
  Card('Intel(R) Arc(TM) A310 Graphics', 1, False);
  Card('Intel(R) Arc(TM) A380 Graphics', 1, False);
  Card('Intel(R) Arc(TM) Pro A40/A50 Graphics', 1, False);
  Card('Intel(R) Arc(TM) A580 Graphics', 2, False);
  Card('Intel(R) Arc(TM) A750 Graphics', 2, False);
  Card('Intel(R) Arc(TM) A770 Graphics', 2, False);
  Card('Intel(R) Arc(TM) B570 Graphics', 2, False);
  Card('Intel(R) Arc(TM) B580 Graphics', 2, False);
  Card('Intel(R) Arc(TM) Pro B50 Graphics', 2, False);

  Card('NVIDIA GeForce GTX 1070', 1, False);
  Card('NVIDIA GeForce GTX 1650', 1, False);
  Card('NVIDIA GeForce GT 1030', 1, False);
  Card('NVIDIA GeForce MX450', 1, False);
  Card('NVIDIA GeForce RTX 3050 Laptop GPU', 1, False);
  Card('NVIDIA GeForce RTX 3060', 2, False);
  Card('NVIDIA GeForce RTX 5060 Laptop GPU', 2, False);
  Card('NVIDIA Quadro P2000', 1, False);
  Card('NVIDIA Quadro RTX 4000', 2, False);

  Card('AMD Radeon RX 6800 XT', 2, False);
  Card('AMD Radeon RX 5700 XT', 2, False);
  Card('Radeon RX 570 Series', 1, False);
  Card('AMD Radeon RX 580 2048SP', 1, False);
  Card('AMD Radeon RX 6500 XT', 1, False);
  Card('AMD Radeon RX 550M', 1, False);
  Card('AMD Radeon RX 560M', 1, False);
  Card('AMD Radeon RX 6800M', 2, False);
  Card('Radeon RX Vega 56', 1, False);
  Card('AMD Radeon Pro W6800', 2, False);
  Card('AMD Radeon(TM) Graphics', 1, True);
  Card('AMD Radeon(TM) Vega 8 Graphics', 1, True);
  Card('AMD Radeon 780M Graphics', 1, False);

  Card('Microsoft Basic Display Adapter', 0, False);
  Card('Parsec Virtual Display Adapter', 0, False);

  Pictures('a short template', '["Graphics"]' + #13#10 + 'resolution_scale = 1   # comment' + #13#10 + '["UI/Presenter"]' + #13#10 +
           'present_effect = "fsr"   # comment' + #13#10);
  if ExpandConstant('{param:TEMPLATE|}') <> '' then begin
    if LoadStringFromFile(ExpandConstant('{param:TEMPLATE}'), Template) then begin
      Contents := Template;
      StringChangeEx(Contents, '__RESOLUTION_SCALE__', '1', True);
      Pictures(ExpandConstant('{param:TEMPLATE}'), Contents);
    end else
      Line(False, 'no such template');
  end;

  SaveStringToFile(ExpandConstant('{src}') + '\result.txt', Text + IntToStr(Wrong) + ' wrong' + #13#10, False);
  Result := False;
end;
