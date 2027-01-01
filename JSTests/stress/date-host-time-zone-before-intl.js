//@ skip if $hostOS == "playstation"

// The list of all time zones is only built for Intl and Temporal. A Date has to know the host's time zone without it,
// and has to agree with Intl once the list is there.

function shouldBe(actual, expected, what) {
    if (actual !== expected)
        throw new Error(`${what}: expected ${expected}, got ${actual}`);
}

const winter = new Date(Date.UTC(2024, 0, 15, 12)), summer = new Date(Date.UTC(2024, 6, 15, 12));
const zones = [
    // what the host says, its primary identifier, minutes behind UTC in January and July
    ["America/Los_Angeles", "America/Los_Angeles", 480, 420],
    ["Europe/Stockholm", "Europe/Stockholm", -60, -120],
    ["Asia/Kathmandu", "Asia/Kathmandu", -345, -345],
    ["Etc/GMT+5", "Etc/GMT+5", 300, 300],
    ["Etc/UCT", "UTC", 0, 0],
    ["Zulu", "UTC", 0, 0],
    ["GMT", "UTC", 0, 0],
    ["GMT+3", "UTC", 0, 0], // no identifier of a time zone
    ["Etc/Unknown", "UTC", 0, 0],
];

function check([host, identifier, january, july]) {
    shouldBe(winter.getTimezoneOffset(), january, `${host} in January`);
    shouldBe(summer.getTimezoneOffset(), july, `${host} in July`);
    return () => {
        shouldBe(new Intl.DateTimeFormat().resolvedOptions().timeZone, identifier, `${host} for Intl`);
        const options = { dateStyle: "short", timeStyle: "long" };
        shouldBe(winter.toLocaleString("en", options), winter.toLocaleString("en", { ...options, timeZone: identifier }), `${host} as text`);
    };
}

// All of them with Date alone first. A new time zone is noticed when the engine is entered, so each has a turn of its own.
const later = [];
function dates(i) {
    if (i == zones.length)
        return intl(0);
    if (!$vm.setHostTimeZone(zones[i][0]))
        throw new Error(`Failed to set the host's time zone to ${zones[i][0]}`);
    setTimeout(() => {
        later.push(check(zones[i]));
        dates(i + 1);
    }, 0);
}
function intl(i) {
    if (i == zones.length)
        return;
    $vm.setHostTimeZone(zones[i][0]);
    setTimeout(() => {
        later[i]();
        check(zones[i])();
        intl(i + 1);
    }, 0);
}
dates(0);
