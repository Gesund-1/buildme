const $ = id => document.getElementById(id);

function appendInline(parent, value) {
  const pattern = /(\*\*[^*]+\*\*|__[^_]+__|`[^`]+`|\*[^*]+\*|_[^_]+_)/g;
  let last = 0;
  let match;

  while ((match = pattern.exec(value)) !== null) {
    if (match.index > last) {
      parent.append(document.createTextNode(value.slice(last, match.index)));
    }

    const token = match[0];
    let node;

    if (token.startsWith("**") || token.startsWith("__")) {
      node = document.createElement("strong");
      node.textContent = token.slice(2, -2);
    } else if (token.startsWith("`")) {
      node = document.createElement("code");
      node.textContent = token.slice(1, -1);
    } else {
      node = document.createElement("em");
      node.textContent = token.slice(1, -1);
    }

    parent.append(node);
    last = pattern.lastIndex;
  }

  if (last < value.length) {
    parent.append(document.createTextNode(value.slice(last)));
  }
}

function renderMessage(element, content, markdown = true) {
  element.replaceChildren();

  if (!markdown) {
    element.textContent = String(content ?? "");
    return;
  }

  const normalized = String(content ?? "")
    .replace(/\\([*_#`])/g, "$1")
    .replace(/\r\n?/g, "\n");

  const lines = normalized.split("\n");
  let paragraph = [];
  let list = null;
  let listType = null;

  function flushParagraph() {
    if (!paragraph.length) return;

    const p = document.createElement("p");
    paragraph.forEach((line, index) => {
      if (index > 0) p.append(document.createElement("br"));
      appendInline(p, line);
    });

    element.append(p);
    paragraph = [];
  }

  function flushList() {
    if (!list) return;
    element.append(list);
    list = null;
    listType = null;
  }

  for (const rawLine of lines) {
    const line = rawLine.trim();

    if (!line) {
      flushParagraph();
      flushList();
      continue;
    }

    const heading = line.match(/^(#{1,3})\s+(.+)$/);
    if (heading) {
      flushParagraph();
      flushList();
      const h = document.createElement("h" + heading[1].length);
      appendInline(h, heading[2]);
      element.append(h);
      continue;
    }

    const unordered = line.match(/^[-*+•]\s+(.+)$/);
    const ordered = line.match(/^\d+[.)]\s+(.+)$/);

    if (unordered || ordered) {
      flushParagraph();
      const type = unordered ? "ul" : "ol";

      if (!list || listType !== type) {
        flushList();
        list = document.createElement(type);
        listType = type;
      }

      const li = document.createElement("li");
      appendInline(li, (unordered || ordered)[1]);
      list.append(li);
      continue;
    }

    flushList();
    paragraph.push(line);
  }

  flushParagraph();
  flushList();
}

let history = [];
let chatId = null;
let busy = false;
let searchTimer = null;

async function api(url, options = {}) {
  const response = await fetch(url, {
    ...options,
    headers: {
      ...(options.body ? {"Content-Type": "application/json"} : {}),
      ...(options.headers || {})
    }
  });

  const data = await response.json();
  if (!response.ok) {
    throw new Error(data.error || "Permintaan gagal.");
  }
  return data;
}

function addMessage(role, content, sources = []) {
  const container = $("messages");
  const article = document.createElement("article");
  article.className = "message " + role;

  const avatar = document.createElement("div");
  avatar.className = "avatar";
  avatar.textContent = role === "user" ? "U" : "G";

  const body = document.createElement("div");
  body.className = "message-body";

  const heading = document.createElement("div");
  heading.className = "message-role";
  heading.textContent = role === "user" ? "Kamu" : "Gemind";

  const text = document.createElement("div");
  text.className = "message-text";
  renderMessage(text, content, role === "assistant");

  body.append(heading, text);

  if (sources.length) {
    const sourceBox = document.createElement("div");
    sourceBox.className = "source-list";

    const title = document.createElement("strong");
    title.textContent = "Sumber lokal: ";

    const names = document.createElement("span");
    names.textContent = sources.join(", ");

    sourceBox.append(title, names);
    body.append(sourceBox);
  }

  article.append(avatar, body);
  const stickToBottom = isNearBottom();
  container.append(article);
  if (stickToBottom) scrollToBottom();
  if (role === "assistant") attachAssistantActions(article, false);
  return text;
}

function setBusy(value) {
  busy = value;
  $("send").disabled = value;
  $("message").disabled = value;
  $("new-chat").disabled = value;
}

function isNearBottom() {
  const area = $("conversation");
  return area.scrollHeight - area.scrollTop - area.clientHeight < 130;
}

function scrollToBottom() {
  const area = $("conversation");
  area.scrollTo({top: area.scrollHeight, behavior: "smooth"});
}

function updateScrollButton() {
  const button = $("scroll-bottom");
  if (!button) return;
  button.classList.toggle("visible", !isNearBottom());
}

function attachAssistantActions(article, allowRegenerate) {
  if (!article) return;
  const body = article.querySelector(".message-body");
  if (!body) return;

  let actions = body.querySelector(".message-actions");
  if (!actions) {
    actions = document.createElement("div");
    actions.className = "message-actions";

    const copy = document.createElement("button");
    copy.type = "button";
    copy.className = "message-action";
    copy.title = "Salin jawaban";
    copy.setAttribute("aria-label", "Salin jawaban");
    copy.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><rect x="8" y="8" width="12" height="12" rx="2"></rect><path d="M16 8V5a2 2 0 0 0-2-2H5a2 2 0 0 0-2 2v9a2 2 0 0 0 2 2h3"></path></svg>';
    copy.addEventListener("click", async () => {
      const text = article.querySelector(".message-text");
      if (!text) return;
      const value = text.innerText;
      try {
        if (navigator.clipboard && window.isSecureContext) {
          await navigator.clipboard.writeText(value);
        } else {
          const field = document.createElement("textarea");
          field.value = value;
          document.body.append(field);
          field.select();
          document.execCommand("copy");
          field.remove();
        }
        copy.title = "Berhasil disalin";
      } catch (error) {
        alert("Tidak dapat menyalin jawaban.");
      }
    });
    actions.append(copy);
    body.append(actions);
  }

  if (allowRegenerate && !actions.querySelector(".regenerate-action")) {
    const retry = document.createElement("button");
    retry.type = "button";
    retry.className = "message-action regenerate-action";
    retry.title = "Buat ulang jawaban";
    retry.setAttribute("aria-label", "Buat ulang jawaban");
    retry.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M20 7v5h-5"></path><path d="M19 12a7 7 0 1 0 1 4"></path></svg>';
    retry.addEventListener("click", () => regenerateAnswer(article, retry));
    actions.append(retry);
  }
}

async function regenerateAnswer(article, button) {
  if (busy || !chatId) return;
  const output = article.querySelector(".message-text");
  if (!output) return;

  const oldAnswer = output.innerText;
  button.disabled = true;
  setBusy(true);
  output.textContent = "Gemind sedang membuat ulang jawaban...";
  output.classList.add("typing");

  try {
    const data = await api("/api/chat/regenerate", {
      method: "POST",
      body: JSON.stringify({chat_id: chatId})
    });

    const answer = data.answer || "Tidak ada jawaban.";
    output.classList.remove("typing");
    renderMessage(output, answer, true);

    const lastAssistant = [...history].reverse().find(
      item => item.role === "assistant"
    );
    if (lastAssistant) lastAssistant.content = answer;

    const oldSources = article.querySelector(".source-list");
    if (oldSources) oldSources.remove();

    if (data.sources && data.sources.length) {
      const sourceBox = document.createElement("div");
      sourceBox.className = "source-list";
      const title = document.createElement("strong");
      title.textContent = "Sumber lokal: ";
      const names = document.createElement("span");
      names.textContent = data.sources.join(", ");
      sourceBox.append(title, names);
      output.parentElement.append(sourceBox);
    }
    await loadChats($("chat-search").value.trim());
  } catch (error) {
    output.classList.remove("typing");
    renderMessage(output, oldAnswer, true);
    alert("Gagal membuat ulang jawaban: " + error.message);
  } finally {
    button.disabled = false;
    setBusy(false);
    updateScrollButton();
  }
}

function showEmpty() {
  $("messages").replaceChildren();
  $("welcome").style.display = "";
}

function showConversation() {
  $("welcome").style.display = "none";
}

async function loadChats(keyword = "") {
  const url = "/api/chats" +
    (keyword ? "?search=" + encodeURIComponent(keyword) : "");
  const data = await api(url);
  const container = $("chat-list");
  container.replaceChildren();

  for (const chat of data.chats || []) {
    const item = document.createElement("div");
    item.className = "chat-list-item" +
      (chat.id === chatId ? " active" : "");

    const open = document.createElement("button");
    open.type = "button";
    open.className = "chat-list-open";
    open.dataset.chatId = chat.id;
    open.textContent = chat.title || "Chat baru";
    open.title = chat.title || "Chat baru";

    const count = document.createElement("span");
    count.className = "chat-list-count";
    count.textContent = String(chat.message_count || 0);

    const remove = document.createElement("button");
    remove.type = "button";
    remove.className = "chat-list-delete";
    remove.dataset.deleteChatId = chat.id;
    remove.textContent = "×";
    remove.title = "Hapus percakapan";
    remove.setAttribute("aria-label", "Hapus " + (chat.title || "chat"));

    item.append(open, count, remove);
    container.append(item);
  }

  if (!data.chats || !data.chats.length) {
    const empty = document.createElement("div");
    empty.className = "chat-list-empty";
    empty.textContent = keyword
      ? "Tidak ada percakapan yang cocok."
      : "Belum ada riwayat chat.";
    container.append(empty);
  }
}

async function createChat() {
  const data = await api("/api/chats", {
    method: "POST",
    body: JSON.stringify({title: "Chat baru"})
  });

  chatId = data.chat_id;
  history = [];
  showEmpty();
  await loadChats();
  $("message").focus();
}

async function openChat(id) {
  if (busy || !id) return;

  const data = await api("/api/chat?id=" + encodeURIComponent(id));
  chatId = data.chat_id;
  history = (data.messages || []).map(item => ({
    role: item.role,
    content: item.content
  }));

  $("messages").replaceChildren();

  if (history.length) {
    showConversation();
    for (const item of history) {
      addMessage(item.role, item.content);
    }
    const assistantMessages = $("messages").querySelectorAll(".message.assistant");
    if (assistantMessages.length) {
      attachAssistantActions(assistantMessages[assistantMessages.length - 1], true);
    }
    scrollToBottom();
  } else {
    showEmpty();
  }

  await loadChats($("chat-search").value.trim());
  $("sidebar").classList.remove("open");
  $("message").focus();
}

async function deleteChat(id) {
  if (!id || busy) return;
  if (!confirm("Hapus percakapan ini beserta seluruh pesannya?")) return;

  await api("/api/chats/delete", {
    method: "POST",
    body: JSON.stringify({chat_id: id, confirm: true})
  });

  if (chatId === id) {
    chatId = null;
    history = [];
    showEmpty();
  }

  await loadChats($("chat-search").value.trim());

  if (!chatId) {
    const data = await api("/api/chats");
    if (data.active_chat_id) {
      await openChat(data.active_chat_id);
    } else {
      await createChat();
    }
  }
}

async function sendMessage(value) {
  const message = value.trim();
  if (!message || busy) return;

  try {
    if (!chatId) await createChat();
  } catch (error) {
    alert("Tidak dapat membuat chat: " + error.message);
    return;
  }

  showConversation();
  addMessage("user", message);
  history.push({role: "user", content: message});

  $("message").value = "";
  resizeInput();

  const output = addMessage("assistant", "Gemind sedang berpikir...");
  output.classList.add("typing");
  setBusy(true);

  try {
    const data = await api("/api/chat", {
      method: "POST",
      body: JSON.stringify({
        chat_id: chatId,
        messages: history.slice(-14)
      })
    });

    chatId = data.chat_id || chatId;
    const answer = data.answer || "Tidak ada jawaban.";

    output.classList.remove("typing");
    renderMessage(output, answer, true);
    attachAssistantActions(output.closest(".message"), true);
    history.push({role: "assistant", content: answer});

    if (data.sources && data.sources.length) {
      const sourceBox = document.createElement("div");
      sourceBox.className = "source-list";

      const title = document.createElement("strong");
      title.textContent = "Sumber lokal: ";

      const names = document.createElement("span");
      names.textContent = data.sources.join(", ");

      sourceBox.append(title, names);
      output.parentElement.append(sourceBox);
    }

    await loadChats($("chat-search").value.trim());
  } catch (error) {
    output.classList.remove("typing");
    renderMessage(output, "Terjadi kesalahan: " + error.message, false);
    history.pop();
  } finally {
    setBusy(false);
    $("message").focus();
  }
}

function updateGemindViewport() {
  const viewport = window.visualViewport;
  const height = viewport ? viewport.height : window.innerHeight;

  document.documentElement.style.setProperty(
    "--gemind-viewport-height",
    Math.max(200, height) + "px"
  );
}

updateGemindViewport();

if (window.visualViewport) {
  window.visualViewport.addEventListener(
    "resize", updateGemindViewport
  );
  window.visualViewport.addEventListener(
    "scroll", updateGemindViewport
  );
}

window.addEventListener("resize", updateGemindViewport);

function resizeInput() {
  const input = $("message");
  const maxHeight = window.matchMedia("(max-width:650px)").matches
    ? 150 : 180;

  input.style.height = "auto";

  const nextHeight = Math.min(input.scrollHeight, maxHeight);
  input.style.height = nextHeight + "px";
  input.style.overflowY =
    input.scrollHeight > maxHeight ? "auto" : "hidden";
}

$("chat-form").addEventListener("submit", event => {
  event.preventDefault();
  sendMessage($("message").value);
});

$("message").addEventListener("input", resizeInput);

$("message").addEventListener("keydown", event => {
  if (event.key === "Enter" && !event.shiftKey) {
    event.preventDefault();
    $("chat-form").requestSubmit();
  }
});

document.querySelectorAll("[data-prompt]").forEach(button => {
  button.addEventListener("click", () => sendMessage(button.dataset.prompt));
});

$("new-chat").addEventListener("click", async () => {
  if (busy) return;
  try {
    await createChat();
    $("sidebar").classList.remove("open");
  } catch (error) {
    alert("Gagal membuat chat: " + error.message);
  }
});

$("chat-list").addEventListener("click", async event => {
  const deleteId = event.target.dataset.deleteChatId;
  const openId = event.target.dataset.chatId;

  try {
    if (deleteId) {
      await deleteChat(deleteId);
    } else if (openId) {
      await openChat(openId);
    }
  } catch (error) {
    alert("Operasi chat gagal: " + error.message);
  }
});

$("chat-search").addEventListener("input", () => {
  clearTimeout(searchTimer);
  searchTimer = setTimeout(() => {
    loadChats($("chat-search").value.trim()).catch(error => {
      console.error(error);
    });
  }, 250);
});

$("chat-home").addEventListener("click", () => {
  $("sidebar").classList.remove("open");
  $("conversation").scrollTop = $("conversation").scrollHeight;
  $("message").focus();
});

$("mobile-menu").addEventListener("click", () => {
  $("sidebar").classList.toggle("open");
});

$("sidebar-back").addEventListener("click", () => {
  $("sidebar").classList.remove("open");
});

document.querySelector(".main").addEventListener("click", event => {
  if (!window.matchMedia("(max-width:650px)").matches) return;
  if (event.target.closest("#mobile-menu")) return;
  $("sidebar").classList.remove("open");
});

async function initializeChat() {
  try {
    const data = await api("/api/chats");

    if (data.active_chat_id) {
      await openChat(data.active_chat_id);
    } else {
      await createChat();
    }
  } catch (error) {
    showEmpty();
    console.error("Inisialisasi riwayat chat gagal:", error);
  }
}

initializeChat();


// Tombol gulir ke pesan terbaru.
(() => {
  const button = document.createElement("button");
  button.id = "scroll-bottom";
  button.type = "button";
  button.className = "scroll-bottom";
  button.title = "Ke pesan terbaru";
  button.setAttribute("aria-label", "Ke pesan terbaru");
  button.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 5v14M6 13l6 6 6-6"></path></svg>';
  button.addEventListener("click", () => {
    scrollToBottom();
    updateScrollButton();
  });
  document.body.append(button);
  $("conversation").addEventListener("scroll", updateScrollButton);
  window.addEventListener("resize", updateScrollButton);
  updateScrollButton();
})();
