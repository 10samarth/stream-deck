const field = document.querySelector("#pairing-key");
const status = document.querySelector("#pairing-status");
const connection = document.querySelector("#connection-status");

async function refreshConnection() {
  try {
    connection.textContent = await browser.runtime.sendMessage({ type: "connection-status" });
  } catch {
    connection.textContent = "Reload the Stream Deck Context add-on to check its connection.";
  }
}

refreshConnection();
setInterval(refreshConnection, 1000);

browser.storage.local.get("pairingKey").then(({ pairingKey }) => {
  field.value = pairingKey ?? "";
});

document.querySelector("form").addEventListener("submit", async event => {
  event.preventDefault();
  await browser.storage.local.set({ pairingKey: field.value });
  status.textContent = "Pairing key saved.";
});

document.querySelector("#forget").addEventListener("click", async () => {
  await browser.storage.local.remove("pairingKey");
  field.value = "";
  status.textContent = "Pairing key removed.";
});
