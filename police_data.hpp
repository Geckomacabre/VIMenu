// VX Overlay: VX Patrol data - our own names, offences, items and radio wording for the police role-play add-on.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Everything here was written for this mod (clean room: no text, data or audio from other police mods).
#pragma once
#include <cstdint>

namespace vx::police::data {

// Persona names (generic, invented combinations).
inline constexpr const char *first_names[] = {
    "Alex", "Jordan", "Casey", "Morgan", "Riley", "Taylor", "Jamie", "Avery", "Quinn", "Drew", "Reese", "Skyler",
    "Dana", "Robin", "Kendall", "Marlon", "Tyrese", "Luis", "Carmen", "Yesenia", "Darnell", "Brandy", "Wesley",
    "Trina", "Hector", "Shonda", "Cody", "Krystal", "Marco", "Latoya", "Dwayne", "Brittany", "Rafael", "Monique",
    "Travis", "Esperanza", "Duane", "Tiffany", "Raul", "Keisha",
};
inline constexpr const char *last_names[] = {
    "Alvarez", "Brooks", "Castillo", "Dawson", "Ellison", "Fuentes", "Garner", "Holloway", "Ibarra", "Jennings",
    "Keller", "Lomax", "Mendez", "Norwood", "Ortega", "Pruitt", "Quintero", "Rourke", "Salazar", "Tidwell",
    "Underhill", "Vance", "Whitfield", "Yates", "Zamora", "Beaumont", "Coleridge", "Delacroix", "Esposito", "Fairbanks",
};

enum licence : uint8_t { LIC_VALID, LIC_SUSPENDED, LIC_EXPIRED, LIC_NONE };
inline constexpr const char *licence_text[] = {"Valid", "SUSPENDED", "Expired", "None on record"};
inline constexpr int licence_odds[] = {78, 9, 8, 5}; // percent

// Citations a traffic stop or ped stop can end with (offence, fine in dollars).
struct offence { const char *name; int fine; };
inline constexpr offence citations[] = {
    {"Speeding", 150},
    {"Reckless driving", 400},
    {"Running a red light", 200},
    {"Failure to signal", 75},
    {"Driving without a licence", 300},
    {"Driving on a suspended licence", 500},
    {"Expired registration", 120},
    {"No proof of insurance", 250},
    {"Unsafe lane change", 150},
    {"Jaywalking", 60},
    {"Public intoxication", 250},
    {"Disorderly conduct", 300},
    {"Driving under the influence", 1000},
    {"Possession of a controlled substance", 750},
};

// Ranks (idea: FirstResponseMP's unit ranks, AGPL-3.0; our own list).
inline constexpr const char *ranks[] = {"Officer", "Senior Officer", "Corporal", "Sergeant", "Deputy", "Trooper", "Detective"};

// Drug test results (index 0 = negative).
inline constexpr const char *drug_results[] = {"Negative", "Cannabis", "Cocaine", "Methamphetamine", "Opioids"};

// Things a frisk can turn up. illegal: grounds for arrest.
struct item { const char *name; bool illegal; int odds; };
inline constexpr item pocket_items[] = {
    {"Wallet", false, 70}, {"Phone", false, 85}, {"Car keys", false, 40}, {"Loose change", false, 50},
    {"Lighter", false, 25}, {"Gum", false, 20}, {"Receipts", false, 35}, {"Sunglasses", false, 20},
    {"Pocket knife", false, 10}, {"Bag of pills (unlabelled)", true, 6}, {"Small bag of powder", true, 5},
    {"Unregistered handgun", true, 4}, {"Stack of stolen credit cards", true, 3}, {"Lock picks", true, 3},
    {"Open container of alcohol", true, 6},
};

// Reasons a person on record may be wanted.
inline constexpr const char *warrants[] = {
    "Failure to appear", "Grand theft auto", "Armed robbery", "Assault", "Burglary", "Probation violation",
    "Possession with intent", "Hit and run",
};

// Radio lines (dispatch box). %s = location, unit call sign, etc. as noted.
inline constexpr const char *radio_on_duty = "DISPATCH: %s, you are on duty. Good luck out there.";
inline constexpr const char *radio_off_duty = "DISPATCH: %s, copy you are off duty.";
inline constexpr const char *radio_call_offer = "DISPATCH: Any unit, report of a %s near %s. Respond code 3.";
inline constexpr const char *radio_call_taken = "%s: Show me responding.";
inline constexpr const char *radio_call_ack = "DISPATCH: Copy, %s responding.";
inline constexpr const char *radio_call_done = "%s: Code 4, scene is clear.";
inline constexpr const char *radio_stop = "%s: Traffic stop, %s%s, plate %s.";
inline constexpr const char *radio_run_plate = "DISPATCH: Plate %s comes back to a %s, registered to %s. %s";
inline constexpr const char *radio_run_id = "DISPATCH: %s, DOB %s. Licence %s. %s";
inline constexpr const char *radio_pursuit = "%s: Suspect is fleeing! In pursuit, requesting backup.";
inline constexpr const char *radio_backup = "DISPATCH: Copy, backup is en route to your location.";
inline constexpr const char *radio_lost = "%s: Lost visual on the suspect.";
inline constexpr const char *radio_escaped = "DISPATCH: All units, suspect has evaded. Resume patrol.";
inline constexpr const char *radio_custody = "%s: One in custody.";
inline constexpr const char *radio_booked = "DISPATCH: Copy, suspect booked. Nice work, %s.";
inline constexpr const char *radio_cite = "%s: Issued a citation for %s, $%d.";

// Callout kinds for v0.1 (one kind; the table grows in v0.2).
inline constexpr const char *callout_reckless = "reckless driver";

} // namespace vx::police::data
