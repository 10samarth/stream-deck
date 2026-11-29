const endpoint = "http://127.0.0.1:3978/api/context/firefox";
const browsing = { kind: "browsing" };
let pairingKey;
let lastMediaTarget;
let browsingTarget;
let connectionStatus = "Waiting for the companion.";
const mediaSources = new Set();

function isMedia(report) {
  return report?.kind === "playing" || report?.kind === "paused";
}

browser.runtime.onConnect.addListener(port => {
  if (port.name !== "stream-deck-media" || port.sender?.tab?.id == null) return;
  const source = { tabId: port.sender.tab.id, frameId: port.sender.frameId, report: null };
  mediaSources.add(source);
  port.onMessage.addListener(report => { source.report = report; });
  port.onDisconnect.addListener(() => mediaSources.delete(source));
});

browser.runtime.onMessage.addListener(message => {
  if (message.type === "connection-status") {
    return Promise.resolve(pairingKey ? connectionStatus : "Paste the companion’s pairing key.");
  }
});

async function activeTab(requireFocus = false) {
  try {
    const window = await browser.windows.getLastFocused();
    if (window.type !== "normal" || (requireFocus && !window.focused)) return null;
    const [tab] = await browser.tabs.query({ active: true, windowId: window.id });
    return tab?.id == null ? null : tab;
  } catch {
    return null;
  }
}

async function readContext(tabId, frameId = 0) {
  if (tabId === null) return browsing;
  try {
    return await browser.tabs.sendMessage(tabId, { type: "read-context" }, { frameId }) ?? browsing;
  } catch {
    // Firefox's internal pages and some privileged sites cannot run content scripts.
    return browsing;
  }
}

async function selectContext(tabId) {
  const main = { tabId, frameId: 0, report: await readContext(tabId) };
  if (main.report.kind === "playing") return main;

  const candidates = [...mediaSources].filter(source => isMedia(source.report));
  const ordered = [
    ...candidates.filter(source => source.tabId === tabId && source.report.kind === "playing"),
    ...candidates.filter(source => source.tabId !== tabId && source.report.kind === "playing"),
    ...candidates.filter(source => source.report.kind === "paused" &&
      (source.tabId === tabId || source.report.target === lastMediaTarget)),
  ];
  for (const source of ordered) {
    const previous = source.report;
    const report = await readContext(source.tabId, source.frameId);
    if (source.report === previous) source.report = report;
    if (isMedia(report) && report.target === source.report?.target) {
      return { ...source, report };
    }
  }
  return main;
}

function isSameTab(first, second) {
  return first !== null && second !== null && first.id === second.id &&
    first.windowId === second.windowId && first.url === second.url;
}

function reportContext(report, tab) {
  if (report.kind !== "browsing" || !tab) {
    browsingTarget = undefined;
    return report;
  }
  if (!browsingTarget || !isSameTab(browsingTarget.tab, tab)) {
    browsingTarget = { tab, id: crypto.randomUUID() };
  }
  return { kind: "browsing", target: browsingTarget.id };
}

async function runBrowsingAction(action, tab) {
  if (action === "closeOtherTabs") {
    const tabs = await browser.tabs.query({ active: false, windowId: tab.windowId });
    const otherIds = tabs.filter(other => other.id !== tab.id).map(other => other.id);
    if (otherIds.length && isSameTab(await activeTab(true), tab)) {
      await browser.tabs.remove(otherIds);
    }
  } else if (action === "toggleBookmark" && tab.url) {
    const bookmarks = await browser.bookmarks.search({ url: tab.url });
    if (!isSameTab(await activeTab(true), tab)) return;
    if (bookmarks.length) {
      await Promise.all(bookmarks.map(bookmark => browser.bookmarks.remove(bookmark.id)));
    } else {
      await browser.bookmarks.create({ title: tab.title || tab.url, url: tab.url });
    }
  }
}

async function exchange() {
  const key = pairingKey;
  if (!key) return;
  const tab = await activeTab();
  const tabId = tab?.id ?? null;
  const selected = await selectContext(tabId);
  const report = reportContext(selected.report, tab);
  lastMediaTarget = isMedia(report) ? report.target : undefined;
  const response = await fetch(endpoint, {
    method: "POST",
    headers: { Authorization: `Bearer ${key}`, "Content-Type": "application/json" },
    body: JSON.stringify(report),
    cache: "no-store",
    credentials: "omit",
    redirect: "error",
    signal: AbortSignal.timeout(750),
  });
  if (!response.ok) {
    connectionStatus = response.status === 401
      ? "The pairing key doesn’t match the companion."
      : "The companion rejected the Firefox context report.";
    return;
  }
  connectionStatus = isMedia(report) ? "Connected to the companion. Playback detected."
    : "Connected to the companion. Waiting for playback.";
  if (response.status !== 200 || selected.tabId === null) return;
  const command = await response.json();
  const browsingCommand = command.action === "closeOtherTabs" || command.action === "toggleBookmark";
  const currentTab = await activeTab(browsingCommand || command.action === "newChat");
  if (typeof command.target !== "string" || command.target.toLowerCase() !== report.target ||
      key !== pairingKey || (currentTab?.id ?? null) !== tabId) return;
  const current = await selectContext(tabId);
  if (browsingCommand) {
    if (report.kind === "browsing" && current.report.kind === "browsing" && isSameTab(currentTab, tab)) {
      await runBrowsingAction(command.action, currentTab);
    }
    return;
  }
  if (current.report.target !== selected.report.target || current.tabId !== selected.tabId ||
      current.frameId !== selected.frameId) return;
  await browser.tabs.sendMessage(selected.tabId, {
    type: "run-context-action",
    target: report.target,
    action: command.action,
  }, { frameId: selected.frameId });
}

async function poll() {
  try {
    await exchange();
  } catch {
    connectionStatus = "Waiting for the companion. Check the Firefox context add-on toggle in Deck Buttons.";
  } finally {
    setTimeout(poll, 400);
  }
}

browser.storage.local.get("pairingKey").then(result => {
  pairingKey = result.pairingKey;
  browser.storage.onChanged.addListener((changes, area) => {
    if (area === "local" && changes.pairingKey) {
      pairingKey = changes.pairingKey.newValue;
      connectionStatus = "Checking the connection.";
    }
  });
  poll();
});
