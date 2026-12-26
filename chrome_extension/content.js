
(() => {
    let lastAcceptedKey = "";
    let lastAcceptedTime = 0;

    const ACCEPTED_PATTERNS = [
        /^accepted$/,
        /^accepted\s*\(\d+\/\d+\s*test cases?\)$/i
    ];

    function isAccepted(text) {
        const normalized = text.replace(/\s+/g, " ").trim();
        return ACCEPTED_PATTERNS.some(pattern => pattern.test(normalized));
    }

    function inspectPage() {
        const candidates = document.querySelectorAll(
            '[data-e2e-locator], [class*="result"], [class*="status"]'
        );

        for (const element of candidates) {
            const text = element.innerText || element.textContent || "";

            if (!isAccepted(text)) continue;

            const key = text.trim();

            // Avoid duplicate events from repeated DOM updates.
            const now = Date.now();

            if (key === lastAcceptedKey && now - lastAcceptedTime < 10000) {
                continue;
            }

            lastAcceptedKey = key;
            lastAcceptedTime = now;

            chrome.runtime.sendMessage({
                type: "LEETCODE_ACCEPTED",
                result: key
            });

            console.log("[AURA] Accepted result detected!");
            break;
        }
    }

    const observer = new MutationObserver(inspectPage);

    observer.observe(document.documentElement, {
        childList: true,
        subtree: true,
        characterData: true
    });

    inspectPage();

    console.log("[AURA] Accepted detector active.");
})();
