const $ = id => document.getElementById(id);

const pages = {
  home: "Home",
  data: "Data",
  backup: "Backup / Restore"
};

function showPage(name) {
  document.querySelectorAll(".page").forEach(el => el.classList.remove("active"));
  document.querySelectorAll(".nav-item").forEach(el => el.classList.remove("active"));
  $("page-" + name).classList.add("active");
  document.querySelector('[data-page="' + name + '"]').classList.add("active");
  $("page-title").textContent = pages[name];

  if (name === "home") loadStats();
  if (name === "data") loadDocuments();
}

document.querySelectorAll(".nav-item").forEach(button => {
  button.addEventListener("click", () => showPage(button.dataset.page));
});

async function getJSON(url, options) {
  const response = await fetch(url, options);
  const data = await response.json();
  if (!response.ok) throw new Error(data.error || "Permintaan gagal.");
  return data;
}

function formatBytes(bytes) {
  if (!bytes) return "0 B";
  const units = ["B", "KB", "MB", "GB"];
  let value = bytes;
  let index = 0;
  while (value >= 1024 && index < units.length - 1) {
    value /= 1024;
    index++;
  }
  return value.toFixed(index ? 2 : 0) + " " + units[index];
}

async function loadStats() {
  try {
    const data = await getJSON("/api/stats");
    $("stat-documents").textContent = data.documents ?? 0;
    $("stat-relations").textContent = data.relations ?? 0;
    $("stat-embeddings").textContent = data.embeddings ?? 0;
    $("stat-size").textContent = formatBytes(data.database_bytes);
    $("stat-dbname").textContent = data.database || "Database";
    $("system-db").textContent = data.database || "-";
  } catch (error) {
    $("system-db").textContent = error.message;
  }
}

async function loadDocuments(query = "") {
  const container = $("documents");
  container.innerHTML = '<div class="empty">Memuat data...</div>';

  try {
    const data = await getJSON("/api/docs?q=" + encodeURIComponent(query));
    const documents = data.documents || [];
    $("doc-count").textContent = documents.length + " data";

    if (!documents.length) {
      container.innerHTML = '<div class="empty">Tidak ada data ditemukan.</div>';
      return;
    }

    container.replaceChildren();

    documents.forEach(item => {
      const article = document.createElement("article");
      article.className = "document";

      const paragraph = document.createElement("p");
      paragraph.textContent = item.text || "(Tidak ada teks)";

      const meta = document.createElement("small");
      meta.textContent = "#" + item.id + " · " + (item.source || "unknown");

      article.append(paragraph, meta);
      container.append(article);
    });
  } catch (error) {
    container.innerHTML = "";
    const message = document.createElement("div");
    message.className = "empty";
    message.textContent = error.message;
    container.append(message);
  }
}

$("search-form").addEventListener("submit", event => {
  event.preventDefault();
  loadDocuments($("search-input").value.trim());
});

$("clear-search").addEventListener("click", () => {
  $("search-input").value = "";
  loadDocuments();
});

$("add-form").addEventListener("submit", async event => {
  event.preventDefault();
  const status = $("add-status");
  status.textContent = "Menyimpan...";

  try {
    const data = await getJSON("/api/add", {
      method: "POST",
      headers: {"Content-Type": "application/json"},
      body: JSON.stringify({
        text: $("knowledge-text").value,
        question: $("knowledge-question").value,
        answer: $("knowledge-answer").value
      })
    });

    status.textContent = data.message;
    if (data.success) {
      $("add-form").reset();
      loadDocuments();
      loadStats();
    }
  } catch (error) {
    status.textContent = error.message;
  }
});

$("restore-button").addEventListener("click", async () => {
  const file = $("restore-file").files[0];
  const status = $("restore-status");

  if (!file) {
    status.textContent = "Pilih file database terlebih dahulu.";
    return;
  }

  if (file.size > 32 * 1024 * 1024) {
    status.textContent = "Ukuran file melebihi 32 MB.";
    return;
  }

  if (!confirm("Restore akan mengganti database aktif. Lanjutkan?")) return;

  status.textContent = "Memeriksa dan memulihkan database...";

  try {
    const data = await getJSON("/api/restore-db", {
      method: "POST",
      headers: {"Content-Type": "application/octet-stream"},
      body: file
    });
    status.textContent = data.message + (data.backup ? " Backup: " + data.backup : "");
    loadStats();
    loadDocuments();
  } catch (error) {
    status.textContent = error.message;
  }
});

$("refresh").addEventListener("click", () => {
  loadStats();
  if ($("page-data").classList.contains("active")) {
    loadDocuments($("search-input").value.trim());
  }
});

loadStats();
