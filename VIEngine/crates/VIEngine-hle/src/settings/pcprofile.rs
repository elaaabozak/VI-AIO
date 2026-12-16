//! The PC profile: lighter values of the title's heaviest picture options
//! on a smaller PC, put in where the player left the option at default.
//!
//! The title's own values (read in the logs of an RTX 5080 run: tessellation,
//! ray-tracing structures, hair and water simulation, soft shadows all at
//! `high`) are made for a Series X. On a card with less memory they keep the
//! card busy every frame and the frame rate falls with it, so a card under
//! 9 GB gets the light profile, one of 9 to 13.5 GB the medium one, and a
//! PC with 16 GB of memory or less fewer high-detail textures. A 16 GB card
//! gets nothing.
//!
//! Only options at `default` (no line in `settings.ini`, no variable) are
//! touched: a value the player set always wins, and the file is never
//! written. `VI_PC_PROFILE` names the profile instead of the hardware:
//! `off`, `light`, `medium` or `auto` (the default).
//!
//! On an AMD card AMD Anti-Lag 2 is turned on the same way (the layer's
//! own default is off), whatever the card's memory, unless
//! `VI_PC_PROFILE=off` or DLSS / FSR upscales (`super::load` checks that).

use super::recommend::{self, Tier};
use viengine_gpu::hwinfo::Vendor;

/// Which lighter values are put in.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Profile {
    /// The title's own values.
    Off,
    /// Cards of 10 to 12 GB.
    Medium,
    /// Cards of 8 GB and less.
    Light,
}

impl Profile {
    pub const fn name(self) -> &'static str {
        match self {
            Profile::Off => "off",
            Profile::Medium => "medium",
            Profile::Light => "light",
        }
    }
}

/// The profile a card with `vram_mb` of its own memory takes (0: not known,
/// left alone).
pub const fn for_card(vram_mb: u64) -> Profile {
    if vram_mb == 0 {
        return Profile::Off;
    }
    match recommend::tier(vram_mb) {
        Tier::Small | Tier::Gb6 | Tier::Gb8 => Profile::Light,
        Tier::Gb12 => Profile::Medium,
        Tier::Gb16 => Profile::Off,
    }
}

/// `VI_PC_PROFILE` as read: `None` for `auto`, unset or anything else.
fn asked(value: Option<&str>) -> Option<Profile> {
    match value.map(|v| v.trim().to_ascii_lowercase()).as_deref() {
        Some("off" | "0" | "none") => Some(Profile::Off),
        Some("medium") => Some(Profile::Medium),
        Some("light" | "low") => Some(Profile::Light),
        _ => None,
    }
}

/// The light profile: the options that cost the card the most each frame.
const LIGHT: &[(&str, &str)] = &[
    ("tessellation", "low"),
    ("bvh_quality", "low"),
    ("rt_local_shadows", "low"),
    ("rt_directional_shadows", "low"),
    ("rt_dynamic_shadows", "off"),
    ("hair_simulation_quality", "low"),
    ("hair_gpu_memory_budget", "medium"),
    ("fur_display_quality", "low"),
    ("water_simulation_quality", "low"),
    ("water_surface_wave_sim_quality", "low"),
    ("water_lighting_quality", "medium"),
    ("water_reflection_ssr", "off"),
    ("shadow_soft_shadows", "medium"),
    ("directional_shadow_quality", "medium"),
    ("local_shadow_quality", "medium"),
    ("mirror_quality", "low"),
    ("volumetrics_lighting_quality", "low"),
    ("shadow_particle_shadows", "off"),
    ("shadow_alpha_tinted_shadows", "off"),
    ("deepsurface_quality", "medium"),
    ("decal_quality", "medium"),
    ("pom_quality", "low"),
    ("grass_lod", "0.75"),
    ("vehicle_hd_count", "1"),
];

/// The medium profile: the heaviest few, one step down.
const MEDIUM: &[(&str, &str)] = &[
    ("tessellation", "medium"),
    ("bvh_quality", "medium"),
    ("hair_simulation_quality", "medium"),
    ("water_simulation_quality", "medium"),
    ("water_surface_wave_sim_quality", "medium"),
    ("shadow_soft_shadows", "medium"),
    ("shadow_particle_shadows", "off"),
];

/// With 16 GB of memory or less: fewer textures at the highest detail.
const LOW_MEMORY: &[(&str, &str)] = &[
    ("people_texture_limit", "high"),
    ("people_props_texture_limit", "high"),
    ("vehicle_texture_limit", "high"),
    ("vehicle_hd_count", "1"),
];

/// The `key = value` pairs a profile and the PC's memory put in, each key
/// once (the first value named wins).
pub fn values(profile: Profile, ram_gb: u64) -> Vec<(&'static str, &'static str)> {
    let mut out: Vec<(&'static str, &'static str)> = Vec::new();
    let lists: [&[(&str, &str)]; 2] = [
        match profile {
            Profile::Off => &[],
            Profile::Medium => MEDIUM,
            Profile::Light => LIGHT,
        },
        if (1..=16).contains(&ram_gb) && profile != Profile::Off { LOW_MEMORY } else { &[] },
    ];
    for &(key, value) in lists.into_iter().flatten() {
        if !out.iter().any(|(k, _)| *k == key) {
            out.push((key, value));
        }
    }
    out
}

/// The layer's own options a card's maker turns on: AMD Anti-Lag 2 on an
/// AMD card (lower input latency; the layer turns it off by itself while
/// frame generation runs).
pub fn vendor_values(vendor: Vendor) -> &'static [(&'static str, &'static str)] {
    match vendor {
        Vendor::Amd => &[("antilag2", "on")],
        _ => &[],
    }
}

/// This run's profile and its values: from `VI_PC_PROFILE`, else this PC.
pub fn this_run() -> (Profile, Vec<(&'static str, &'static str)>) {
    let hw = recommend::hardware();
    let asked = asked(std::env::var("VI_PC_PROFILE").ok().as_deref());
    let profile = asked.unwrap_or_else(|| for_card(hw.vram_mb));
    let mut list = values(profile, hw.ram_gb);
    if asked != Some(Profile::Off) {
        list.extend_from_slice(vendor_values(hw.vendor));
    }
    (profile, list)
}

#[cfg(test)]
mod tests {
    use super::*;
    use viengine_game::settings::SETTINGS;

    #[test]
    fn cards_take_their_profile_by_memory() {
        assert_eq!(for_card(0), Profile::Off);
        assert_eq!(for_card(4096), Profile::Light);
        assert_eq!(for_card(6144), Profile::Light);
        assert_eq!(for_card(8031), Profile::Light);
        assert_eq!(for_card(12282), Profile::Medium);
        assert_eq!(for_card(15977), Profile::Off);
        assert_eq!(for_card(24576), Profile::Off);
    }

    #[test]
    fn the_variable_names_a_profile_or_leaves_it_to_the_pc() {
        assert_eq!(asked(Some("off")), Some(Profile::Off));
        assert_eq!(asked(Some(" Light ")), Some(Profile::Light));
        assert_eq!(asked(Some("medium")), Some(Profile::Medium));
        assert_eq!(asked(Some("auto")), None);
        assert_eq!(asked(None), None);
    }

    #[test]
    fn a_big_card_gets_nothing_even_with_little_memory() {
        assert!(values(Profile::Off, 8).is_empty());
        assert!(values(Profile::Off, 32).is_empty());
    }

    #[test]
    fn every_value_is_one_of_its_options_choices_and_each_key_comes_once() {
        for profile in [Profile::Light, Profile::Medium] {
            for ram in [8, 32] {
                let list = values(profile, ram);
                for (i, (key, value)) in list.iter().enumerate() {
                    let def = SETTINGS.iter().find(|s| s.key == *key).unwrap_or_else(|| panic!("{key} is an option"));
                    assert!(
                        super::super::parse(def, value).is_some_and(|p| p.is_some()),
                        "{key} = {value} is one of its choices"
                    );
                    assert!(!list[..i].iter().any(|(k, _)| k == key), "{key} comes once");
                }
            }
        }
    }

    #[test]
    fn an_amd_card_gets_anti_lag_2_and_others_nothing() {
        assert_eq!(vendor_values(Vendor::Amd), &[("antilag2", "on")]);
        assert!(vendor_values(Vendor::Nvidia).is_empty());
        assert!(vendor_values(Vendor::Intel).is_empty());
        let def = SETTINGS.iter().find(|s| s.key == "antilag2").expect("an option");
        assert_eq!(super::super::parse(def, "on"), Some(Some(1)));
    }

    #[test]
    fn the_lod_hold_and_the_layers_own_options_are_left_alone() {
        for (key, _) in values(Profile::Light, 8) {
            assert_ne!(key, super::super::LOD_KEY);
            let def = SETTINGS.iter().find(|s| s.key == key).expect("an option");
            assert!(def.target.in_block(), "{key} is a field of the title's block");
        }
    }
}
