//! tests/modelkeys.cpp in Rust: models' 64-bit keys through the natives that end in _64, and 32-bit hashes through the
//! ones that were there before. tests/modelkeys.py runs both.
use vicehook::natives::{ENTITY, MISC, PED, PLAYER, STREAMING};
use vicehook::{log, model_key, wait, Vector3};

vicehook::plugin!(main);

fn ask_game() {
    let key = model_key("banshee");
    let half = key as u32;
    log(&format!(
        "modelkeys Rust: IS_MODEL_VALID: key {}, wrong key {}, half {}",
        STREAMING::IS_MODEL_VALID_64(key) as i32,
        STREAMING::IS_MODEL_VALID_64(key + 1) as i32,
        STREAMING::IS_MODEL_VALID(half) as i32
    ));
    log(&format!(
        "modelkeys Rust: IS_MODEL_A_VEHICLE {}, IS_MODEL_A_PED {}",
        STREAMING::IS_MODEL_A_VEHICLE_64(key) as i32,
        STREAMING::IS_MODEL_A_PED_64(key) as i32
    ));
    // A model that isn't loaded, still isn't a second later, and is there after the request: a work light or a ped
    let models = [0xA896_82D2_9831_7E30, 0x05FE_32FB_3876_D61D];
    let Some(key) = models
        .into_iter()
        .find(|&k| !STREAMING::HAS_MODEL_LOADED_64(k))
    else {
        log("modelkeys Rust: REQUEST_MODEL: every model was loaded already");
        return;
    };
    wait(1000);
    let early = STREAMING::HAS_MODEL_LOADED_64(key);
    STREAMING::REQUEST_MODEL_64(key, false);
    let mut ms = 0;
    while ms < 10000 && !STREAMING::HAS_MODEL_LOADED_64(key) {
        wait(100);
        ms += 100;
    }
    log(&format!(
        "modelkeys Rust: REQUEST_MODEL: key {key:016X}, loaded before {}, after {} in {ms} ms, half {}",
        early as i32,
        STREAMING::HAS_MODEL_LOADED_64(key) as i32,
        STREAMING::HAS_MODEL_LOADED(key as u32) as i32
    ));
    STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED_64(key);
}

fn keys() {
    let (at, lamp) = (Vector3::new(0.0, 0.0, 0.0), 0x8F8A_D121_1E7C_A63B);
    log("keys");
    STREAMING::IS_MODEL_VALID_64(lamp);
    STREAMING::IS_MODEL_VALID_64(0x4892_BE1F_9E76_DE37);
    PED::IS_PED_MODEL_64(PLAYER::PLAYER_PED_ID(), model_key("banshee"));
    ENTITY::CREATE_MODEL_SWAP_64(at, 5.0, model_key("banshee"), lamp, true);
}

// As plugins call them today: this has to build and send the same
fn hashes() {
    let at = Vector3::new(0.0, 0.0, 0.0);
    let valid: fn(u32) -> bool = STREAMING::IS_MODEL_VALID;
    let inferred = "2658590263".parse().unwrap_or(0);
    log("hashes");
    STREAMING::IS_MODEL_VALID(0x9E76_DE37);
    STREAMING::IS_MODEL_VALID(inferred);
    STREAMING::IS_MODEL_VALID(-1636377033i32 as u32);
    STREAMING::IS_MODEL_VALID(b'\x05'.into());
    valid(0x9E76_DE37);
    PED::IS_PED_MODEL(PLAYER::PLAYER_PED_ID(), 0x9E76_DE37);
    ENTITY::CREATE_MODEL_SWAP(at, 5.0, 0x9E76_DE37, 5, true);
    let _ = MISC::GET_GAME_TIMER();
    log("end");
}

fn main() {
    while !ENTITY::DOES_ENTITY_EXIST(PLAYER::PLAYER_PED_ID()) {
        wait(1000);
    }
    ask_game();
    if std::env::var_os("MODELKEYS_ALL").is_some() {
        keys(); // these change the world
        hashes();
    }
}
