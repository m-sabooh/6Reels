// Compile VODKA's own mods.rs, with a minimal config for an isolated
// extra directory. Never point this toggle test at a user's installation.
#![allow(dead_code)]
#[path = "../../../build/mods.rs"]
mod mods;
mod config {
    use std::path::{Path, PathBuf};
    #[derive(Default)]
    pub struct Config { pub paths: Paths, pub launch: Launch }
    #[derive(Default)]
    pub struct Launch { pub mfg_unlocker: PathBuf }
    #[derive(Default)]
    pub struct Paths {
        pub larp_exe: PathBuf, pub mods_dir: PathBuf, pub game_dir: PathBuf,
        pub data_dir: PathBuf, pub cache_dir: PathBuf, pub shader_replace: PathBuf,
    }
    pub fn validate_runner_target(_: &Path) -> anyhow::Result<()> {
        anyhow::bail!("No game runner in this test")
    }
}
fn main() -> anyhow::Result<()> {
    let mut cfg = config::Config::default();
    cfg.paths.mods_dir = std::env::current_dir()?.join("build").join("launcher-test").join("mods");
    let enable = std::env::args().nth(1).unwrap() == "enable";
    let list = mods::list(&cfg);
    assert!(list.warnings.is_empty(), "{:?}", list.warnings);
    assert_eq!(list.mods.len(), 2);
    let item = list.mods.iter().find(|m| m.name == "6Reels.asi").unwrap();
    assert!(!item.conflict && !item.shadowed && item.enabled != enable);
    assert_eq!(item.via_vice_hook, item.enabled);
    let path = mods::set_enabled(&cfg, &item.path, enable)?;
    assert!(path.is_file());
    assert_eq!(path.file_name().unwrap(),if enable {"6Reels.asi"} else {"6Reels.asi.disabled"});
    println!("PASS VODKA scan and toggle {}",path.display());
    Ok(())
}
