function makeTarget() {
  // randomUUID is restricted to secure contexts, while media can also run over HTTP.
  const bytes = crypto.getRandomValues(new Uint8Array(16));
  bytes[6] = (bytes[6] & 0x0f) | 0x40;
  bytes[8] = (bytes[8] & 0x3f) | 0x80;
  const hex = Array.from(bytes, byte => byte.toString(16).padStart(2, "0")).join("");
  return [hex.slice(0, 8), hex.slice(8, 12), hex.slice(12, 16),
    hex.slice(16, 20), hex.slice(20)].join("-");
}

const chatGPT = window === window.top && location.origin === "https://chatgpt.com";
const chatTarget = chatGPT ? makeTarget() : null;
let media;
let mediaSource;
let mediaTarget;
let mediaPort;

function selectMedia(element) {
  const source = element?.srcObject ?? element?.currentSrc;
  if (element === media && source === mediaSource) return;
  media = element;
  mediaSource = source;
  mediaTarget = element ? makeTarget() : undefined;
}

function canControl(element) {
  return element?.isConnected && !element.ended &&
    (element.currentSrc || element.srcObject);
}

function playbackContext() {
  if (!canControl(media) || (media.srcObject ?? media.currentSrc) !== mediaSource) {
    selectMedia(undefined);
  }

  if (!media || media.paused) {
    const playing = [...document.querySelectorAll("video, audio")]
      .find(element => canControl(element) && !element.paused);
    if (playing) selectMedia(playing);
  }
  return media ? { kind: media.paused ? "paused" : "playing", target: mediaTarget }
    : chatGPT ? { kind: "chatgpt", target: chatTarget } : { kind: "browsing" };
}

function publishPlayback() {
  const report = playbackContext();
  if (report.kind !== "playing" && report.kind !== "paused") {
    mediaPort?.disconnect();
    mediaPort = undefined;
    return;
  }
  if (!mediaPort) {
    const port = browser.runtime.connect({ name: "stream-deck-media" });
    mediaPort = port;
    port.onDisconnect.addListener(() => {
      if (mediaPort === port) mediaPort = undefined;
    });
  }
  mediaPort.postMessage(report);
}

for (const eventName of ["play", "playing", "pause", "ended", "emptied"]) {
  document.addEventListener(eventName, event => {
    if (!(event.target instanceof HTMLMediaElement)) return;
    if ((eventName === "play" || eventName === "playing") && canControl(event.target)) {
      selectMedia(event.target);
    }
    publishPlayback();
  }, true);
}
window.addEventListener("pageshow", publishPlayback);
publishPlayback();

browser.runtime.onMessage.addListener(message => {
  if (message.type === "read-context") return Promise.resolve(playbackContext());
  if (message.type !== "run-context-action") return;
  const current = playbackContext();
  if (message.target !== current.target) return;

  if (message.action === "pause" && current.kind === "playing") {
    media.pause();
  } else if (message.action === "play" && current.kind === "paused") {
    return media.play().catch(() => {});
  } else if (message.action === "newChat" && current.kind === "chatgpt" &&
             document.visibilityState === "visible") {
    location.assign("https://chatgpt.com/");
  }
});
