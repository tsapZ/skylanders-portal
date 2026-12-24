// weak_gpu.iss: [Code] for the six games' setups (#include it inside [Code]). Whether this PC's graphics
// card runs the games slowly at 2x, so the setup's "Internal resolution" field starts at 1 instead of 2
// (the owner's wish, 2026-11-05: weak cards get 1x). The same list as Core of Light's src/gpu_tier.cpp,
// which passes /SCALE=1 for them: at 2x the games are limited by the graphics card even on fast ones
// (Swap Force, Trap Team and Imaginators about 66-70 FPS in their levels on an RX 6800 XT), so a card
// a third as fast runs them at about 30 (a player's GTX 1070, 2026-11-05).
//
// By name, through WMI's Win32_VideoController: its AdapterRAM stops at 4 GB, so the memory can't
// decide. Only real cards count (NVIDIA, AMD / Radeon, Intel); virtual displays (Parsec, remote
// desktop, Microsoft Basic Display) are skipped. One strong card makes the PC strong: a laptop's
// second, integrated chip doesn't matter. No WMI or no card found: not weak (2x as before).

// A model number not followed by another digit or a laptop card's M: "RX 570" in "RX 570" and "RX 570 4GB", not in
// "RX 5700"; "A770" in "A770 Graphics", not in "A770M".
function WeakGpuHasModel(Upper, Model: String): Boolean;
var
  P, E: Integer;
begin
  Result := False;
  P := Pos(Model, Upper);
  while P > 0 do begin
    E := P + Length(Model);
    if (E > Length(Upper)) or (((Upper[E] < '0') or (Upper[E] > '9')) and (Upper[E] <> 'M')) then begin
      Result := True;
      Exit;
    end;
    Upper := Copy(Upper, P + 1, Length(Upper));
    P := Pos(Model, Upper);
  end;
end;

// Intel's Arc cards that are strong enough for 2x: the desktop ones, by model. Every other Arc is weak: the graphics
// inside a processor ("Intel(R) Arc(TM) Graphics", "Intel(R) Arc(TM) 140V GPU (16GB)", "... 130T GPU", "... B390 GPU"),
// the laptop cards (the same models with an M, "A770M") and the small A310 / A380 / Pro A40 / Pro A50. A 140V ran
// Spyro's Adventure at 30 to 32 FPS at 2x (a player's report, 2026-11-29). An unknown new Arc starts at 1x.
function StrongArc(U: String): Boolean;
begin
  Result := WeakGpuHasModel(U, 'A580') or WeakGpuHasModel(U, 'A750') or WeakGpuHasModel(U, 'A770') or
            WeakGpuHasModel(U, 'B570') or WeakGpuHasModel(U, 'B580') or WeakGpuHasModel(U, 'B770') or
            WeakGpuHasModel(U, 'PRO A60') or WeakGpuHasModel(U, 'PRO B50') or WeakGpuHasModel(U, 'PRO B60');
end;

// 0: not a real graphics card (a virtual display), 1: weak at 2x, 2: strong enough.
function WeakGpuClass(Name: String): Integer;
var
  U: String;
begin
  U := Uppercase(Name);
  Result := 0;
  if Pos('INTEL', U) > 0 then begin
    // Everything but Arc is integrated, and most of Arc is weak too.
    if (Pos('ARC', U) > 0) and StrongArc(U) then Result := 2 else Result := 1;
  end else if Pos('NVIDIA', U) > 0 then begin
    // The GTX cards (up to the 16 series), GT and MX, the old Quadros and the smallest RTX.
    if (Pos('GTX', U) > 0) or (Pos(' GT ', U) > 0) or (Pos(' MX', U) > 0) or
       ((Pos('QUADRO', U) > 0) and (Pos('RTX', U) = 0)) or (Pos('RTX 3050', U) > 0) or
       (Pos('RTX 2050', U) > 0) then Result := 1 else Result := 2;
  end else if (Pos('AMD', U) > 0) or (Pos('RADEON', U) > 0) then begin
    // The integrated ones have no RX in their name ("AMD Radeon(TM) Graphics", "Radeon 780M
    // Graphics", "Radeon Vega 8 Graphics"); then the cards before the RX 5700 and the small RX 6000s.
    if (Pos('RX ', U) = 0) and (Pos('PRO W', U) = 0) then Result := 1
    else if (Pos('RX 4', U) > 0) or (Pos('RX 5300', U) > 0) or (Pos('RX 5500', U) > 0) or
            (Pos('RX 5600', U) > 0) or (Pos('RX 6300', U) > 0) or (Pos('RX 6400', U) > 0) or
            (Pos('RX 6500', U) > 0) or (Pos('VEGA', U) > 0) or
            WeakGpuHasModel(U, 'RX 550') or WeakGpuHasModel(U, 'RX 560') or WeakGpuHasModel(U, 'RX 570') or
            WeakGpuHasModel(U, 'RX 580') or WeakGpuHasModel(U, 'RX 590') or
            // The laptops' own, with an M.
            WeakGpuHasModel(U, 'RX 540M') or WeakGpuHasModel(U, 'RX 550M') or WeakGpuHasModel(U, 'RX 560M') or
            WeakGpuHasModel(U, 'RX 580M') then Result := 1
    else Result := 2;
  end;
end;

function WeakGraphicsCard: Boolean;
var
  Locator, Service, Items: Variant;
  I, Kind: Integer;
  AnyWeak, AnyStrong: Boolean;
begin
  Result := False;
  AnyWeak := False;
  AnyStrong := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\CIMV2');
    Items := Service.ExecQuery('SELECT Name FROM Win32_VideoController');
    for I := 0 to Items.Count - 1 do begin
      Kind := WeakGpuClass(Items.ItemIndex(I).Name);
      if Kind = 1 then AnyWeak := True;
      if Kind = 2 then AnyStrong := True;
    end;
  except
    Exit;
  end;
  Result := AnyWeak and not AnyStrong;
end;

// Slow graphics inside the processor: Intel's (all but Arc, which runs "Performance" at 45 to 57 FPS) and AMD's older ones ("AMD Radeon(TM) Graphics", "Radeon Vega 8 Graphics";
// the newer "Radeon 780M Graphics" is about twice as fast and stays out).
function SlowIntegratedGpu(Name: String): Boolean;
var
  U: String;
begin
  U := Uppercase(Name);
  if Pos('INTEL', U) > 0 then
    Result := Pos('ARC', U) = 0
  else
    Result := ((Pos('AMD', U) > 0) or (Pos('RADEON', U) > 0)) and (Pos('RX ', U) = 0) and (Pos('PRO W', U) = 0) and
              ((Pos('VEGA', U) > 0) or (Pos('RADEON(TM) GRAPHICS', U) > 0) or (Pos('RADEON GRAPHICS', U) > 0));
end;

// True when every real graphics card of this PC is one of those.
function SlowIntegratedGraphicsOnly: Boolean;
var
  Locator, Service, Items: Variant;
  I: Integer;
  Name: String;
  AnySlow, AnyOther: Boolean;
begin
  Result := False;
  AnySlow := False;
  AnyOther := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\CIMV2');
    Items := Service.ExecQuery('SELECT Name FROM Win32_VideoController');
    for I := 0 to Items.Count - 1 do begin
      Name := Items.ItemIndex(I).Name;
      if WeakGpuClass(Name) <> 0 then begin
        if SlowIntegratedGpu(Name) then AnySlow := True else AnyOther := True;
      end;
    end;
  except
    Exit;
  end;
  Result := AnySlow and not AnyOther;
end;

// A line for the 3D scene's size, right above the internal resolution (their table is the same).
function WithSceneSize(Contents, SceneSize: String): String;
begin
  Result := Contents;
  StringChangeEx(Result, #10 + 'resolution_scale = 1 ', #10 + 'scene_size = "' + SceneSize + '"' + #13#10 + 'resolution_scale = 1 ', True);
end;

// A new settings file's picture on such a PC: the games' preset "Fastest" (F4 > Graphics) instead of "Performance". On an Iris Xe laptop
// (2026-12-23) that is 37 instead of 28 FPS in Spyro's Adventure and about 42 instead of 27 in Swap Force. The template's line
// present_effect = "fsr" is swapped, everything else stays.
function FastestPictureText(Contents, SceneSize: String): String;
begin
  Result := WithSceneSize(Contents, SceneSize);
  StringChangeEx(Result, 'present_effect = "fsr"', 'present_effect = "bilinear"', True);
end;

// Every other new settings file at 1x: the preset "Performance" as the menu sets it, the scene as large as on the console. Without the line
// the games draw it at 1280x720, up to one and a half times the pixels (27 instead of 38 FPS in Swap Force on that laptop).
function PerformancePictureText(Contents: String): String;
begin
  Result := WithSceneSize(Contents, '');
end;

// What the six setups call for a new settings file (an existing one is never written): the picture that goes with the chosen internal
// resolution. SceneSize: the game's own for "Fastest". 2x and more stay as the template has them, "Quality" at 2x.
function FastestPicture(Contents, SceneSize: String; Scale: Integer): String;
begin
  Result := Contents;
  if Scale <> 1 then Exit;
  if SlowIntegratedGraphicsOnly then Result := FastestPictureText(Contents, SceneSize) else Result := PerformancePictureText(Contents);
end;
