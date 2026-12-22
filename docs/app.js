(function () {
  const KERNEL_REPO = "cq61tech/rakuen-9810-kernel";
  const RKM_REPO = "cq61tech/Rakuen-Kernel-Manager";
  const KERNEL_FALLBACK = "https://github.com/" + KERNEL_REPO + "/releases/latest";
  const RKM_FALLBACK = "https://github.com/" + RKM_REPO + "/releases/latest";

  // 1) Slow blur-to-sharp reveal observer
  const reveals = document.querySelectorAll(".reveal");
  if ("IntersectionObserver" in window) {
    const io = new IntersectionObserver(
      (entries) => {
        entries.forEach((entry) => {
          if (entry.isIntersecting) {
            entry.target.classList.add("is-visible");
            io.unobserve(entry.target);
          }
        });
      },
      { threshold: 0.08, rootMargin: "0px 0px -30px 0px" }
    );
    reveals.forEach((el) => io.observe(el));
  } else {
    reveals.forEach((el) => el.classList.add("is-visible"));
  }

  // Trigger hero elements right away after first paint
  requestAnimationFrame(() => {
    document.querySelectorAll(".hero .reveal").forEach((el) => {
      el.classList.add("is-visible");
    });
  });

  // 2) Spring press feedback for touch devices
  document.querySelectorAll(".springable").forEach((el) => {
    el.addEventListener("pointerdown", () => el.classList.add("is-pressed"));
    const release = () => el.classList.remove("is-pressed");
    el.addEventListener("pointerup", release);
    el.addEventListener("pointercancel", release);
    el.addEventListener("pointerleave", release);
  });

  // 3) Modals (Changelog, Lightbox)
  const changelogModal = document.getElementById("changelogModal");
  const lightboxModal = document.getElementById("lightboxModal");
  const lightboxImg = document.getElementById("lightboxImg");

  function openModal(modal) {
    if (!modal) return;
    modal.classList.add("open");
    modal.setAttribute("aria-hidden", "false");
    document.body.style.overflow = "hidden";
  }

  function closeModal(modal) {
    if (!modal) return;
    modal.classList.remove("open");
    modal.setAttribute("aria-hidden", "true");
    document.body.style.overflow = "";
  }

  document.getElementById("openChangelogBtn")?.addEventListener("click", () => openModal(changelogModal));

  document.querySelectorAll("[data-close-modal]").forEach((btn) => {
    btn.addEventListener("click", () => {
      closeModal(btn.closest(".modal-backdrop"));
    });
  });

  [changelogModal, lightboxModal].forEach((m) => {
    m?.addEventListener("click", (e) => {
      if (e.target === m) closeModal(m);
    });
  });

  document.addEventListener("keydown", (e) => {
    if (e.key === "Escape") {
      [changelogModal, lightboxModal].forEach(closeModal);
    }
  });

  document.querySelectorAll("[data-zoom-src]").forEach((wrap) => {
    wrap.addEventListener("click", () => {
      const src = wrap.getAttribute("data-zoom-src");
      const alt = wrap.getAttribute("data-zoom-alt") || "";
      if (src && lightboxImg) {
        lightboxImg.src = src;
        lightboxImg.alt = alt;
        openModal(lightboxModal);
      }
    });
  });

  // Hide empty preview rows if screenshots were not added yet
  window.addEventListener("load", () => {
    document.querySelectorAll(".preview-row").forEach((row) => {
      const cards = Array.from(row.querySelectorAll(".preview-card"));
      const anyVisible = cards.some((c) => c.style.display !== "none");
      if (!anyVisible) row.style.display = "none";
    });
  });

  // 4) Fetch latest GitHub releases for Kernel + RKM
  function formatMB(bytes) {
    if (!bytes || bytes <= 0) return "";
    return (bytes / (1024 * 1024)).toFixed(1) + " MB";
  }

  function escapeHtml(str) {
    return str
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;");
  }

  function formatInline(str) {
    return escapeHtml(str)
      .replace(
        /\[([^\]]+)\]\((https?:\/\/[^\s)]+)\)|(https?:\/\/[^\s<)]+)/g,
        (_, label, mdUrl, bareUrl) => {
          const url = mdUrl || bareUrl;
          const text = label || bareUrl;
          return '<a class="text-link" href="' + url + '" target="_blank" rel="noopener">' + text + "</a>";
        }
      )
      .replace(/\*\*(.+?)\*\*/g, "<strong>$1</strong>")
      .replace(/`([^`]+)`/g, "<code>$1</code>");
  }

  function renderMarkdownBasic(md) {
    if (!md) return "<p>No release notes published for this tag.</p>";
    const lines = md.replace(/\r\n/g, "\n").split("\n");
    let html = "";
    let inList = false;

    for (const raw of lines) {
      const line = raw.trim();
      if (!line) {
        if (inList) {
          html += "</ul>";
          inList = false;
        }
        continue;
      }
      if (/^#{1,3}\s+/.test(line)) {
        if (inList) {
          html += "</ul>";
          inList = false;
        }
        html += "<h4>" + escapeHtml(line.replace(/^#{1,3}\s+/, "")) + "</h4>";
      } else if (/^[-*]\s+/.test(line)) {
        if (!inList) {
          html += "<ul>";
          inList = true;
        }
        html += "<li>" + formatInline(line.replace(/^[-*]\s+/, "")) + "</li>";
      } else {
        if (inList) {
          html += "</ul>";
          inList = false;
        }
        html += "<p>" + formatInline(line) + "</p>";
      }
    }
    if (inList) html += "</ul>";
    return html;
  }

  async function loadKernelRelease() {
    const versionEl = document.getElementById("releaseVersion");
    const dateEl = document.getElementById("releaseDate");
    const dlBtn = document.getElementById("dlKernel");
    const dlMeta = document.getElementById("dlKernelMeta");
    const clTitle = document.getElementById("changelogTitle");
    const clBody = document.getElementById("changelogBody");

    try {
      const res = await fetch("https://api.github.com/repos/" + KERNEL_REPO + "/releases/latest", {
        headers: { Accept: "application/vnd.github+json" }
      });
      if (!res.ok) throw new Error("API status " + res.status);
      const data = await res.json();

      const tag = data.tag_name || "Latest";
      const published = data.published_at ? data.published_at.slice(0, 10) : "";
      if (versionEl) versionEl.textContent = tag;
      if (dateEl && published) dateEl.textContent = "Released " + published;
      if (clTitle) clTitle.textContent = "Kernel Changelog (" + tag + ")";
      if (clBody) clBody.innerHTML = renderMarkdownBasic(data.body);

      const assets = Array.isArray(data.assets) ? data.assets : [];
      const zips = assets.filter((a) => /\.zip$/i.test(a.name || ""));
      const aniZips = zips.filter((a) => /-ANI-/i.test(a.name || ""));
      if (dlBtn) dlBtn.href = data.html_url || KERNEL_FALLBACK;
      if (dlMeta) {
        if (aniZips.length > 0) {
          dlMeta.textContent = tag + " · " + aniZips.length + " ANI ZIPs (starlte / star2lte / crownlte)";
        } else if (zips.length > 0) {
          dlMeta.textContent = tag + " · " + zips.length + " ZIPs";
        } else {
          dlMeta.textContent = tag + " · starlte · star2lte · crownlte";
        }
      }
    } catch (_) {
      if (versionEl) versionEl.textContent = "Latest";
      if (dateEl) dateEl.textContent = "GitHub Releases";
      if (clBody) {
        clBody.innerHTML =
          '<p>Could not load release notes right now. View directly on <a class="text-link" href="' +
          KERNEL_FALLBACK +
          '" target="_blank" rel="noopener">GitHub Releases</a>.</p>';
      }
    }
  }

  async function loadRkmRelease() {
    const rkmBtn = document.getElementById("dlRkm");
    const rkmMeta = document.getElementById("dlRkmMeta");

    try {
      const res = await fetch("https://api.github.com/repos/" + RKM_REPO + "/releases/latest", {
        headers: { Accept: "application/vnd.github+json" }
      });
      if (!res.ok) throw new Error("No release yet");
      const data = await res.json();
      const tag = data.tag_name || "Latest";
      const assets = Array.isArray(data.assets) ? data.assets : [];
      const apk = assets.find((a) => /\.apk$/i.test(a.name || ""));

      if (apk && rkmBtn) {
        rkmBtn.href = apk.browser_download_url;
        if (rkmMeta) rkmMeta.textContent = tag + " · " + formatMB(apk.size);
      } else if (rkmBtn) {
        rkmBtn.href = data.html_url || RKM_FALLBACK;
        if (rkmMeta) rkmMeta.textContent = tag + " · GitHub Releases";
      }
    } catch (_) {
      if (rkmBtn) rkmBtn.href = RKM_FALLBACK;
      if (rkmMeta) rkmMeta.textContent = "io.github.cq61tech.rkm · GitHub Releases";
    }
  }

  loadKernelRelease();
  loadRkmRelease();
})();
