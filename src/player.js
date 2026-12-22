// Called in the top-level WebView only. Return bounded numeric metadata, never
// URLs, cookies, text, pixels or identifiers belonging to an account.
(action, expected, muted) => {
    if (location.origin !== "https://www.instagram.com" ||
        !/^\/(?:reels|reels?\/[\w-]+)\/?$/.test(location.pathname)) return "blocked";

    const visible = el => {
        const r = el.getBoundingClientRect();
        return r.width > 0 && r.height > 0 && r.left < innerWidth && r.right > 0 &&
            r.top < innerHeight && r.bottom > 0 && el.checkVisibility({opacityProperty:true,visibilityProperty:true});
    };
    const prompts = 'dialog[open],[role="dialog"],[aria-modal="true"],input[type="password"],' +
        'input[autocomplete="one-time-code"],input[name="username"],form[action*="login"],' +
        'a[href^="/accounts/login"],iframe[src*="challenge"],[role="menu"]';
    if ([...document.querySelectorAll(prompts)].some(visible)) return "blocked";
    const players = [...document.querySelectorAll("video")];
    if (!players.length) return "novideo";
    const videos = players.filter(v => {
        if (!visible(v) || v.readyState < 2 || !v.videoWidth) return false;
        const r = v.getBoundingClientRect();
        const w = Math.min(innerWidth, r.right) - Math.max(0, r.left);
        const h = Math.min(innerHeight, r.bottom) - Math.max(0, r.top);
        return w > Math.min(240,innerWidth*.4) && h > innerHeight * .42 && h*w >= r.width*r.height*.82;
    });
    if (videos.length !== 1) return videos.length ? "multiple" : "waiting";
    const v = videos[0], rect = v.getBoundingClientRect();
    let w = rect.width, h = rect.height;
    if (getComputedStyle(v).objectFit === "contain") {
        const scale = Math.min(w/v.videoWidth, h/v.videoHeight);
        w = v.videoWidth*scale;
        h = v.videoHeight*scale;
    }
    const x = Math.round(Math.max(0,rect.left+(rect.width-w)/2));
    const y = Math.round(Math.max(0,rect.top+(rect.height-h)/2));
    w = Math.min(innerWidth-x, Math.round(w));
    h = Math.min(innerHeight-y, Math.round(h));
    if (w < 100 || h < 100) return "waiting";
    // Instagram can put transparent playback controls several wrappers
    // above the video. Only accept overlays in the same single-player box.
    const center = document.elementFromPoint(x+w/2,y+h/2);
    let container = v;
    while (container && !container.contains(center)) container = container.parentElement;
    if (!container || container === document.body || container === document.documentElement ||
        (container !== v && container.querySelectorAll("video").length !== 1)) return "covered";
    // Require a local, unambiguous English accessibility label. Never select
    // the first heart on the whole page, a comment action or a coordinate.
    let button = null, label = "";
    for (let box = v.parentElement; box && box !== document.body; box = box.parentElement) {
        if (box.querySelectorAll("video").length !== 1) break;
        const buttons = new Map();
        for (const icon of box.querySelectorAll('[aria-label="Like"],[aria-label="Unlike"]')) {
            const b = icon.closest('button,[role="button"]');
            if (!b || !visible(icon) || !visible(b)) continue;
            if (b.closest('[role="dialog"],[role="listitem"],li') && !b.closest('[role="listitem"],li')?.contains(v))
                continue;
            const a = icon.getAttribute("aria-label");
            if (buttons.has(b) && buttons.get(b) !== a) return "waiting";
            buttons.set(b, a);
        }
        if (!buttons.size) continue;
        if (buttons.size === 1) {
            const [[b,a]] = buttons;
            const r = b.getBoundingClientRect();
            const top = document.elementFromPoint(r.left+r.width/2, r.top+r.height/2);
            if (b.contains(top) && !b.matches(':disabled,[aria-disabled="true"]') &&
                r.top >= rect.top-8 && r.bottom <= rect.bottom+80 &&
                (!b.hasAttribute("aria-pressed") || b.getAttribute("aria-pressed") === String(a === "Unlike"))) {
                button = b;
                label = a;
            }
        }
        break;
    }
    const now = performance.now(), bounds = [x,y,w,h,innerWidth,innerHeight].join(",");
    let s = window.__sixReelsPlayer;
    if (!s || s.v !== v || s.src !== v.currentSrc || s.stream !== v.srcObject || s.path !== location.pathname || s.bounds !== bounds) {
        s = window.__sixReelsPlayer = {v,src:v.currentSrc,stream:v.srcObject,path:location.pathname,bounds,
            token:crypto.getRandomValues(new Uint32Array(1))[0] % 2147483646 + 1};
    }
    // WebView2's audio switch cannot unmute a video muted by the page.
    // Leave desktop setup alone and only adjust the verified player.
    if (muted !== null) {
        if (v.muted !== muted) v.muted = muted;
        if (!muted && v.volume === 0) v.volume = 1;

        // Hide only the small sound control over the lower-right video corner.
        // Opacity preserves layout and leaves the underlying video intact.
        for (const icon of document.querySelectorAll('svg[aria-label],button[aria-label],[role="button"][aria-label]')) {
            if (!/^(?:unmute|mute|toggle audio|audio is (?:muted|playing)|turn sound (?:on|off))[.]?$/i.test(icon.getAttribute("aria-label"))) continue;
            const badge = icon.closest('button,[role="button"]') || icon;
            if (badge.contains(v) || badge.style.opacity === "0") continue;
            const r = badge.getBoundingClientRect();
            const dx = x+w-r.left-r.width/2, dy = y+h-r.top-r.height/2;
            if (r.width > 0 && r.width <= 96 && r.height > 0 && r.height <= 96 &&
                dx >= 0 && dx <= 110 && dy >= 0 && dy <= 110)
                badge.style.setProperty("opacity","0","important");
        }
    }
    if (s.button !== button || s.label !== label) {
        s.button = button;
        s.label = label;
        s.since = now;
    }
    const settled = now - s.since >= 550;
    let targetX = 0, targetY = 0;
    if (action === 3 && expected === s.token && settled && label === "Like" && !s.sent && navigator.onLine) {
        const r = button.getBoundingClientRect();
        const cx = Math.round(r.left+r.width/2), cy = Math.round(r.top+r.height/2);
        if (cx>0 && cy>0 && cx<innerWidth && cy<innerHeight && button.contains(document.elementFromPoint(cx,cy))) {
            // Cancel input if the player or heart changes between the read
            // and WebView2 delivering the user's mouse press.
            const guard = new AbortController();
            const verify = e => {
                if (!button.contains(e.target) || !v.isConnected || s.src !== v.currentSrc ||
                    s.stream !== v.srcObject || s.path !== location.pathname ||
                    (!button.matches('[aria-label="Like"]') && !button.querySelector('[aria-label="Like"]')) ||
                    button.matches('[aria-pressed="true"],[aria-disabled="true"]') ||
                    button.querySelector('[aria-label="Unlike"]')) {
                    e.preventDefault();
                    e.stopImmediatePropagation();
                }
                if (e.type === "click") guard.abort();
            };
            for (const name of ["pointerdown","mousedown","pointerup","mouseup","click"])
                window.addEventListener(name,verify,{capture:true,signal:guard.signal});
            setTimeout(()=>guard.abort(),500);
            s.sent = now;
            targetX = cx;
            targetY = cy;
        }
    }
    let heart = 0;
    // The page can optimistically flip the heart and later undo it.
    // No DOM state proves that a Like reached account activity.
    if (s.sent && now - s.sent < 2500) heart = 3;
    else if (settled && label === "Unlike") heart = 2;
    else if (s.sent) heart = 4;
    else if (settled && label === "Like" && navigator.onLine) heart = 1;
    return [s.token,heart,bounds,targetX,targetY].join(",");
}
