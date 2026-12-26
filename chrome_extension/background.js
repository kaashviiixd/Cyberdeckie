const ESP32_URL = "http://172.20.10.11/api/leetcode";

let lastReportedState = null;
let isSyncing = false;

async function getLeetCodeTabState() {
    const tabs = await chrome.tabs.query({
        url: [
            "https://leetcode.com/*",
            "http://leetcode.com/*",
            "https://www.leetcode.com/*",
            "http://www.leetcode.com/*"
        ]
    });

    return tabs.length > 0;
}

async function syncLeetCodeState(force = false) {
    if (isSyncing) return;

    isSyncing = true;

    try {
        const isOpen = await getLeetCodeTabState();

        if (!force && isOpen === lastReportedState) {
            return;
        }

        const response = await fetch(ESP32_URL, {
            method: "POST",
            headers: {
                "Content-Type": "application/json"
            },
            body: JSON.stringify({
                open: isOpen
            })
        });

        if (!response.ok) {
            throw new Error(`ESP32 responded with ${response.status}`);
        }

        lastReportedState = isOpen;

        console.log(
            `AURA LeetCode status synced: ${isOpen ? "OPEN" : "CLOSED"}`
        );

    } catch (error) {
        console.error("AURA sync failed:", error);
    } finally {
        isSyncing = false;
    }
}

// New or removed tabs
chrome.tabs.onCreated.addListener(() => syncLeetCodeState(true));
chrome.tabs.onRemoved.addListener(() => syncLeetCodeState(true));

// URL changes, including navigation into or away from LeetCode
chrome.tabs.onUpdated.addListener(() => syncLeetCodeState(true));

// Chrome window changes
chrome.windows.onRemoved.addListener(() => syncLeetCodeState(true));

// Periodic recovery if ESP32 temporarily disconnects
chrome.alarms.create("auraSync", {
    periodInMinutes: 0.5
});

chrome.alarms.onAlarm.addListener(() => syncLeetCodeState(true));

// Initial state
syncLeetCodeState(true);
chrome.runtime.onMessage.addListener((message) => {
    if (message.type === "LEETCODE_ACCEPTED") {
        console.log("[AURA] Accepted submission received.");

        fetch("http://172.20.10.11/api/leetcode/accepted", {
            method: "POST"
        })
        .then(response => {
            if (!response.ok) {
                throw new Error(`ESP32 error: ${response.status}`);
            }

            console.log("[AURA] Celebration trigger sent!");
        })
        .catch(error => {
            console.error("[AURA] Celebration trigger failed:", error);
        });
    }
});
