#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

mod bridge;

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let exit_code = bridge::ffi::run_qt_app(&args);
    std::process::exit(exit_code);
}
