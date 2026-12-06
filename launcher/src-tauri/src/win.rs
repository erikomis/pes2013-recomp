//! What the launcher does differently on Windows, where the port builds and
//! runs on Vulkan (docs/WINDOWS.md). The macOS tools the rest of the launcher
//! calls have their counterparts here:
//!
//! - the scripts are tools/windows/*.ps1 (run.ps1, rebuild.ps1, install_deps.ps1,
//!   setup_toolkit.ps1), run by Windows PowerShell 5.1, which every Windows 10
//!   and 11 has;
//! - a port folder's own settings are in tools/windows/local.ps1 (`$env:NAME =
//!   'value'` lines, e.g. PES_BUILD on another drive), which the scripts read and
//!   the launcher reads too, so it finds the build where they put it;
//! - disc images are attached with Mount-DiskImage (read-only) and show up as a
//!   drive letter instead of a folder under /Volumes;
//! - the build tools come from winget and vcpkg (install_deps.ps1) instead of
//!   Homebrew and Apple's Command Line Tools.
//!
//! Every function here is plain Rust or a PowerShell one-liner; nothing new is
//! linked in. On other systems the module compiles but is not called.

use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

/// The port's run script, under the port folder.
pub const RUN_PS1: &str = "tools/windows/run.ps1";
/// The rebuild script, under the port folder.
pub const REBUILD_PS1: &str = "tools/windows/rebuild.ps1";
/// The dependency installer, under the port folder.
pub const DEPS_PS1: &str = "tools/windows/install_deps.ps1";
/// The game's executable name.
pub const EXE_NAME: &str = "PES2013Recomp.exe";
/// The build folder's name under <port>/build when PES_BUILD does not move it.
pub const BUILD_DIR: &str = "BLUS31029-win";

/// No console window for a child of the launcher.
pub fn hidden(cmd: &mut Command) -> &mut Command {
    crate::no_console(cmd)
}

/// A lower priority for a long job (the install, a rebuild), like `nice -n 10`.
#[cfg(windows)]
pub fn below_normal(cmd: &mut Command) -> &mut Command {
    use std::os::windows::process::CommandExt;
    const CREATE_NO_WINDOW: u32 = 0x0800_0000;
    const BELOW_NORMAL_PRIORITY_CLASS: u32 = 0x0000_4000;
    cmd.creation_flags(CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS)
}
#[cfg(not(windows))]
pub fn below_normal(cmd: &mut Command) -> &mut Command {
    cmd
}

/// Windows PowerShell 5.1 (always there), else whatever `powershell` resolves to.
pub fn powershell() -> PathBuf {
    let sys = std::env::var_os("SystemRoot").map(PathBuf::from).unwrap_or_else(|| PathBuf::from(r"C:\Windows"));
    let p = sys.join(r"System32\WindowsPowerShell\v1.0\powershell.exe");
    if p.is_file() {
        p
    } else {
        PathBuf::from("powershell.exe")
    }
}

/// `powershell -NoProfile -ExecutionPolicy Bypass -File <script> <args...>`.
pub fn ps_file(script: &Path) -> Command {
    let mut cmd = Command::new(powershell());
    cmd.args(["-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File"]).arg(script);
    cmd
}

/// Run a PowerShell command and return its standard output when it succeeded.
/// Output comes back as UTF-8 (the console code page would mangle accents).
pub fn ps(script: &str) -> Option<String> {
    let full = format!("[Console]::OutputEncoding = [Text.Encoding]::UTF8; $ErrorActionPreference = 'Stop'; {script}");
    let mut cmd = Command::new(powershell());
    cmd.args(["-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-Command", &full]);
    let out = hidden(&mut cmd).stdin(Stdio::null()).stderr(Stdio::null()).output().ok()?;
    if !out.status.success() {
        return None;
    }
    Some(String::from_utf8_lossy(&out.stdout).into_owned())
}

/// A string as a PowerShell single-quoted literal. PowerShell also takes the
/// typographic single quotes (U+2018..U+201B) as quote marks, so each of them
/// is doubled like ' (as CodeGeneration.EscapeSingleQuotedStringContent does):
/// a disc image called PES’13.iso must not end the string.
pub fn ps_quote(v: &str) -> String {
    let mut out = String::with_capacity(v.len() + 2);
    out.push('\'');
    for c in v.chars() {
        out.push(c);
        if matches!(c, '\'' | '\u{2018}' | '\u{2019}' | '\u{201A}' | '\u{201B}') {
            out.push(c);
        }
    }
    out.push('\'');
    out
}

// ---------------------------------------------------------------------------
// A port folder's local.ps1
// ---------------------------------------------------------------------------

/// The `$env:NAME = 'value'` (or "value") lines of `<root>/tools/windows/local.ps1`,
/// in order; anything else in the file is ignored.
pub fn local_env(root: &Path) -> Vec<(String, String)> {
    let Ok(text) = std::fs::read_to_string(root.join("tools/windows/local.ps1")) else { return Vec::new() };
    parse_local(&text)
}

pub fn parse_local(text: &str) -> Vec<(String, String)> {
    let mut out = Vec::new();
    for line in text.lines() {
        let l = line.trim().trim_start_matches('\u{feff}');
        let Some(rest) = l.strip_prefix("$env:") else { continue };
        let Some((name, value)) = rest.split_once('=') else { continue };
        let name = name.trim();
        if name.is_empty() || !name.chars().all(|c| c.is_ascii_alphanumeric() || c == '_') {
            continue;
        }
        let v = value.trim();
        let parsed = if let Some(inner) = v.strip_prefix('\'') {
            inner.find('\'').map(|end| inner[..end].to_string())
        } else if let Some(inner) = v.strip_prefix('"') {
            inner.find('"').map(|end| inner[..end].to_string())
        } else {
            None
        };
        if let Some(p) = parsed {
            out.push((name.to_string(), p));
        }
    }
    out
}

/// A variable the scripts would use for this port folder: the launcher's own
/// environment first (as env.ps1 reads it), else the folder's local.ps1.
pub fn port_var(root: &Path, name: &str) -> Option<String> {
    if let Some(v) = std::env::var_os(name).filter(|v| !v.is_empty()) {
        return Some(v.to_string_lossy().into_owned());
    }
    local_env(root).into_iter().rev().find(|(k, _)| k == name).map(|(_, v)| v).filter(|v| !v.is_empty())
}

/// The game's executable for this port folder (PES_BUILD, else build/BLUS31029-win).
pub fn build_exe(root: &Path) -> PathBuf {
    let dir = port_var(root, "PES_BUILD").map(PathBuf::from).unwrap_or_else(|| root.join("build").join(BUILD_DIR));
    dir.join(EXE_NAME)
}

/// game/ for this port folder (PES_GAME, else <root>/game): EBOOT.elf lives there.
pub fn game_dir(root: &Path) -> PathBuf {
    port_var(root, "PES_GAME").map(PathBuf::from).unwrap_or_else(|| root.join("game"))
}

/// The disc image run.ps1 mounts: PES_ISO, else the first *.iso in game_iso.
pub fn port_iso(root: &Path) -> Option<PathBuf> {
    if let Some(p) = port_var(root, "PES_ISO").map(PathBuf::from).filter(|p| p.is_file()) {
        return Some(p);
    }
    let mut v: Vec<PathBuf> = std::fs::read_dir(root.join("game_iso"))
        .into_iter()
        .flatten()
        .flatten()
        .map(|e| e.path())
        .filter(|p| p.extension().is_some_and(|e| e.eq_ignore_ascii_case("iso")))
        .collect();
    v.sort();
    v.into_iter().next()
}

// ---------------------------------------------------------------------------
// Drives and disc images
// ---------------------------------------------------------------------------

/// The drive roots that exist now (C:\ .. Z:\).
pub fn drive_roots() -> Vec<PathBuf> {
    (b'C'..=b'Z').map(|c| PathBuf::from(format!("{}:\\", c as char))).filter(|p| p.exists()).collect()
}

/// Disc images attached now: (image path, its drive roots).
pub fn attached_images() -> Vec<(String, Vec<String>)> {
    let script = "Get-CimInstance -Namespace root/Microsoft/Windows/Storage -ClassName MSFT_DiskImage | \
                  Where-Object { $_.Attached } | ForEach-Object { \
                  $l = ($_ | Get-Volume -ErrorAction SilentlyContinue | Where-Object DriveLetter | ForEach-Object { \"$($_.DriveLetter):\\\" }) -join '|'; \
                  \"$($_.ImagePath)`t$l\" }";
    let Some(out) = ps(script) else { return Vec::new() };
    out.lines()
        .filter_map(|l| {
            let (img, drives) = l.trim_end().split_once('\t')?;
            Some((img.to_string(), drives.split('|').filter(|d| !d.is_empty()).map(str::to_string).collect()))
        })
        .collect()
}

/// Attach an image read-only (or find it already attached) and return its drive root.
pub fn attach_image(image: &Path) -> Result<PathBuf, String> {
    let img = image.to_string_lossy().into_owned();
    if let Some((_, drives)) = attached_images().into_iter().find(|(i, _)| i.eq_ignore_ascii_case(&img)) {
        if let Some(d) = drives.into_iter().next() {
            return Ok(PathBuf::from(d));
        }
    }
    let script = format!(
        "$d = Mount-DiskImage -ImagePath {} -Access ReadOnly -StorageType ISO -PassThru; \
         for ($i = 0; $i -lt 20; $i++) {{ $v = $d | Get-Volume -ErrorAction SilentlyContinue | Where-Object DriveLetter; \
         if ($v) {{ \"$($v.DriveLetter):\\\"; exit 0 }}; Start-Sleep -Milliseconds 250 }}; exit 1",
        ps_quote(&img)
    );
    let out = ps(&script).ok_or_else(|| format!("{img}: Windows could not mount the image"))?;
    let d = out.lines().map(str::trim).find(|l| l.len() == 3 && l.ends_with(":\\")).ok_or_else(|| format!("{img}: mounted, but no drive letter"))?;
    Ok(PathBuf::from(d))
}

/// Detach the image behind a drive root.
pub fn detach_image(image: &str) -> Result<(), String> {
    ps(&format!("Dismount-DiskImage -ImagePath {} | Out-Null", ps_quote(image))).map(|_| ()).ok_or_else(|| format!("{image}: could not eject it"))
}

// ---------------------------------------------------------------------------
// Files, links, space
// ---------------------------------------------------------------------------

#[cfg(windows)]
#[link(name = "kernel32")]
extern "system" {
    fn GetDiskFreeSpaceExW(dir: *const u16, avail: *mut u64, total: *mut u64, free: *mut u64) -> i32;
    fn SetThreadExecutionState(flags: u32) -> u32;
}

/// Keep the PC awake (and the screen on) while the calling thread says so:
/// the Windows side of "Keep the Mac awake" (caffeinate -i there).
pub fn keep_awake(on: bool) {
    #[cfg(windows)]
    {
        const ES_CONTINUOUS: u32 = 0x8000_0000;
        const ES_SYSTEM_REQUIRED: u32 = 0x0000_0001;
        const ES_DISPLAY_REQUIRED: u32 = 0x0000_0002;
        // SAFETY: a flags-only call with no pointers.
        unsafe {
            SetThreadExecutionState(if on { ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED } else { ES_CONTINUOUS });
        }
    }
    #[cfg(not(windows))]
    let _ = on;
}

/// Free space, in GB, on the drive that holds `p` (or its nearest existing parent).
#[cfg(windows)]
pub fn free_gb(p: &Path) -> Option<u64> {
    use std::os::windows::ffi::OsStrExt;
    let mut at = p.to_path_buf();
    while !at.exists() {
        at = at.parent()?.to_path_buf();
    }
    let wide: Vec<u16> = at.as_os_str().encode_wide().chain(std::iter::once(0)).collect();
    let (mut avail, mut total, mut free) = (0u64, 0u64, 0u64);
    // SAFETY: a NUL-terminated wide path and three out-parameters the call fills.
    let ok = unsafe { GetDiskFreeSpaceExW(wide.as_ptr(), &mut avail, &mut total, &mut free) };
    (ok != 0).then(|| avail >> 30)
}
#[cfg(not(windows))]
pub fn free_gb(_p: &Path) -> Option<u64> {
    None
}

/// Open a link in the default browser.
pub fn open_url(url: &str) -> Result<(), String> {
    let mut cmd = Command::new("rundll32.exe");
    cmd.args(["url.dll,FileProtocolHandler", url]);
    hidden(&mut cmd).spawn().map(|_| ()).map_err(|e| e.to_string())
}

/// Show a folder in Explorer, or a file selected in its folder.
pub fn reveal(target: &Path, select: bool) -> Result<(), String> {
    let mut cmd = Command::new("explorer.exe");
    if select {
        cmd.arg(format!("/select,{}", target.display()));
    } else {
        cmd.arg(target);
    }
    // explorer answers 1 even when it worked: only a failure to start counts
    cmd.spawn().map(|_| ()).map_err(|e| e.to_string())
}

/// A Windows shortcut (.lnk) through WScript.Shell.
pub fn write_shortcut(lnk: &Path, target: &Path, args: &str, workdir: &Path, icon: Option<&Path>, description: &str) -> Result<(), String> {
    let icon_line = icon.map(|i| format!("$s.IconLocation = {};", ps_quote(&i.to_string_lossy()))).unwrap_or_default();
    let script = format!(
        "$w = New-Object -ComObject WScript.Shell; $s = $w.CreateShortcut({}); $s.TargetPath = {}; $s.Arguments = {}; \
         $s.WorkingDirectory = {}; $s.Description = {}; {} $s.Save()",
        ps_quote(&lnk.to_string_lossy()),
        ps_quote(&target.to_string_lossy()),
        ps_quote(args),
        ps_quote(&workdir.to_string_lossy()),
        ps_quote(description),
        icon_line
    );
    ps(&script).map(|_| ()).ok_or_else(|| format!("{}: could not write the shortcut", lnk.display()))
}

/// The user's Desktop folder (OneDrive can move it).
pub fn desktop_dir() -> PathBuf {
    ps("[Environment]::GetFolderPath('Desktop')")
        .map(|s| PathBuf::from(s.trim()))
        .filter(|p| p.is_dir())
        .unwrap_or_else(|| crate::home().join("Desktop"))
}

/// The Start menu's Programs folder for this user.
pub fn start_menu_dir() -> Option<PathBuf> {
    ps("[Environment]::GetFolderPath('Programs')").map(|s| PathBuf::from(s.trim())).filter(|p| p.is_dir())
}

// ---------------------------------------------------------------------------
// What the build needs (install_deps.ps1 installs it)
// ---------------------------------------------------------------------------

fn on_path(exe: &str) -> bool {
    let mut cmd = Command::new("where.exe");
    cmd.arg(exe);
    hidden(&mut cmd).stdout(Stdio::null()).stderr(Stdio::null()).status().is_ok_and(|s| s.success())
}

fn program_files() -> PathBuf {
    std::env::var_os("ProgramFiles").map(PathBuf::from).unwrap_or_else(|| PathBuf::from(r"C:\Program Files"))
}

/// Visual Studio (Build Tools) with the C++ workload, through vswhere.
pub fn vs_cpp() -> Option<PathBuf> {
    let pf86 = std::env::var_os("ProgramFiles(x86)").map(PathBuf::from).unwrap_or_else(|| PathBuf::from(r"C:\Program Files (x86)"));
    let vswhere = pf86.join(r"Microsoft Visual Studio\Installer\vswhere.exe");
    if !vswhere.is_file() {
        return None;
    }
    let mut cmd = Command::new(vswhere);
    cmd.args(["-products", "*", "-latest", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"]);
    let out = hidden(&mut cmd).stderr(Stdio::null()).output().ok()?;
    let p = PathBuf::from(String::from_utf8_lossy(&out.stdout).trim());
    p.is_dir().then_some(p)
}

/// Python 3.12 through the py launcher, or a python on PATH that is 3.12.
pub fn python312() -> bool {
    let mut cmd = Command::new("py");
    cmd.args(["-3.12", "-c", "import sys"]);
    if hidden(&mut cmd).stdout(Stdio::null()).stderr(Stdio::null()).status().is_ok_and(|s| s.success()) {
        return true;
    }
    let mut cmd = Command::new("python");
    cmd.args(["-c", "import sys; sys.exit(0 if sys.version_info[:2] >= (3, 12) else 1)"]);
    hidden(&mut cmd).stdout(Stdio::null()).stderr(Stdio::null()).status().is_ok_and(|s| s.success())
}

/// A vcpkg tree with sdl2, glslang and the Vulkan headers for x64-windows,
/// looked for as env.ps1's Find-Vcpkg does (`port`'s parent included).
pub fn vcpkg(port: Option<&Path>) -> Option<PathBuf> {
    let mut cands: Vec<PathBuf> = Vec::new();
    if let Some(v) = std::env::var_os("VCPKG_ROOT").filter(|v| !v.is_empty()) {
        cands.push(PathBuf::from(v));
    }
    if let Some(parent) = port.and_then(Path::parent) {
        cands.push(parent.join("vcpkg"));
        for e in std::fs::read_dir(parent).into_iter().flatten().flatten() {
            cands.push(e.path().join("vcpkg"));
        }
    }
    cands.push(crate::home().join("vcpkg"));
    cands.push(PathBuf::from(r"C:\vcpkg"));
    // another port's vcpkg (the same three packages), one folder down from the
    // Desktop, the user folder or the launcher's data folder
    for base in [crate::home().join("Desktop"), crate::home(), crate::data_root()] {
        cands.push(base.join("vcpkg"));
        for e in std::fs::read_dir(&base).into_iter().flatten().flatten() {
            cands.push(e.path().join("vcpkg"));
        }
    }
    cands.into_iter().find(|c| {
        let i = c.join(r"installed\x64-windows\include");
        c.join(r"scripts\buildsystems\vcpkg.cmake").is_file() && i.join(r"SDL2\SDL.h").is_file() && i.join(r"vulkan\vulkan.h").is_file() && i.join("glslang").is_dir()
    })
}

/// VCPKG_ROOT for the scripts, when a vcpkg with the packages was found
/// somewhere their own search (beside the port folder) would not look.
pub fn vcpkg_env(port: Option<&Path>) -> Option<(String, String)> {
    vcpkg(port).map(|p| ("VCPKG_ROOT".to_string(), p.to_string_lossy().into_owned()))
}

/// What install_deps.ps1 provides, as (name, present, detail).
pub fn deps(port: Option<&Path>) -> Vec<(&'static str, bool, String)> {
    let llvm = program_files().join(r"LLVM\bin\clang-cl.exe");
    let vs = vs_cpp();
    let vc = vcpkg(port);
    vec![
        ("git", on_path("git.exe"), String::new()),
        ("cmake", on_path("cmake.exe"), String::new()),
        ("ninja", on_path("ninja.exe"), String::new()),
        ("python 3.12", python312(), String::new()),
        ("llvm", llvm.is_file(), llvm.to_string_lossy().into_owned()),
        ("visual studio build tools", vs.is_some(), vs.map(|p| p.to_string_lossy().into_owned()).unwrap_or_default()),
        ("vcpkg", vc.is_some(), vc.map(|p| p.to_string_lossy().into_owned()).unwrap_or_default()),
    ]
}

/// The names of what is still missing.
pub fn deps_missing(port: Option<&Path>) -> Vec<String> {
    deps(port).into_iter().filter(|(_, ok, _)| !ok).map(|(n, _, _)| n.to_string()).collect()
}

// ---------------------------------------------------------------------------
// Reports and Steam
// ---------------------------------------------------------------------------

/// Windows version, CPU, memory and GPUs, one "key: value" per line.
pub fn system_summary() -> String {
    ps("$o = Get-CimInstance Win32_OperatingSystem; $c = Get-CimInstance Win32_Processor | Select-Object -First 1; \
        $g = (Get-CimInstance Win32_VideoController | ForEach-Object { $_.Name }) -join ', '; \
        \"windows: $($o.Caption) $($o.Version)`ncpu: $($c.Name.Trim())`nmemory: $([math]::Round($o.TotalVisibleMemorySize / 1MB)) GB`ngpu: $g\"")
    .unwrap_or_default()
}

/// Steam's folder: HKCU\Software\Valve\Steam\SteamPath, else the default place.
pub fn steam_root() -> PathBuf {
    let mut cmd = Command::new("reg.exe");
    cmd.args(["query", r"HKCU\Software\Valve\Steam", "/v", "SteamPath"]);
    if let Some(out) = hidden(&mut cmd).stderr(Stdio::null()).output().ok().filter(|o| o.status.success()) {
        let text = String::from_utf8_lossy(&out.stdout);
        if let Some(v) = text.lines().find_map(|l| l.split_once("REG_SZ").map(|(_, v)| v.trim().to_string())) {
            let p = PathBuf::from(v.replace('/', "\\"));
            if p.is_dir() {
                return p;
            }
        }
    }
    let pf86 = std::env::var_os("ProgramFiles(x86)").map(PathBuf::from).unwrap_or_else(|| PathBuf::from(r"C:\Program Files (x86)"));
    pf86.join("Steam")
}

/// Whether steam.exe is running.
pub fn steam_running() -> bool {
    let mut cmd = Command::new("tasklist");
    cmd.args(["/FI", "IMAGENAME eq steam.exe", "/NH", "/FO", "CSV"]);
    hidden(&mut cmd).stderr(Stdio::null()).output().is_ok_and(|o| String::from_utf8_lossy(&o.stdout).to_ascii_lowercase().contains("\"steam.exe\""))
}

/// Ask Steam to quit (steam.exe -shutdown saves its files first).
pub fn steam_quit() -> Result<(), String> {
    let exe = steam_root().join("steam.exe");
    if !exe.is_file() {
        return Err("steam.exe not found".into());
    }
    Command::new(exe).arg("-shutdown").spawn().map(|_| ()).map_err(|e| e.to_string())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn local_ps1_lines() {
        let t = "\u{feff}# comment\n$env:PES_ISO      = 'E:\\PES 2013\\a.iso'\n$env:PS3_AA = \"smaa\"\n$env:BAD-NAME = 'x'\n  $env:PES_BUILD = 'E:\\b' # moved\nSet-Default 'X' 'y'\n";
        let v = parse_local(t);
        assert_eq!(
            v,
            vec![
                ("PES_ISO".to_string(), "E:\\PES 2013\\a.iso".to_string()),
                ("PS3_AA".to_string(), "smaa".to_string()),
                ("PES_BUILD".to_string(), "E:\\b".to_string()),
            ]
        );
    }

    #[test]
    fn quoting() {
        assert_eq!(ps_quote("it's"), "'it''s'");
        // the typographic single quotes end a PowerShell string as well
        assert_eq!(ps_quote("PES\u{2019}13'; calc; '"), "'PES\u{2019}\u{2019}13''; calc; '''");
        for q in ['\u{2018}', '\u{2019}', '\u{201A}', '\u{201B}'] {
            assert_eq!(ps_quote(&q.to_string()), format!("'{q}{q}'"));
        }
    }
}
