// ── Mobile menu ──────────────────────────────────────────────
function toggleMenu() {
  const menu = document.getElementById("mobileMenu");
  const hamburger = document.getElementById("hamburger");
  const open = menu.classList.toggle("open");
  hamburger.classList.toggle("active", open);
  hamburger.setAttribute("aria-expanded", String(open));
}

// Close the menu on Escape or on a click outside of it.
document.addEventListener("keydown", (event) => {
  if (event.key === "Escape") {
    document.getElementById("mobileMenu").classList.remove("open");
    document.getElementById("hamburger").classList.remove("active");
  }
});

// Let the hamburger open the menu with the keyboard.
document.getElementById("hamburger").addEventListener("keydown", (event) => {
  if (event.key === "Enter" || event.key === " ") {
    event.preventDefault();
    toggleMenu();
  }
});

document.addEventListener("click", (event) => {
  const menu = document.getElementById("mobileMenu");
  const hamburger = document.getElementById("hamburger");
  if (
    menu.classList.contains("open") &&
    !menu.contains(event.target) &&
    !hamburger.contains(event.target)
  ) {
    menu.classList.remove("open");
    hamburger.classList.remove("active");
  }
});

// ── Scroll reveal ────────────────────────────────────────────
const observer = new IntersectionObserver(
  (entries) => {
    entries.forEach((entry) => {
      if (!entry.isIntersecting) return;

      entry.target.classList.add("visible");

      // Animate benchmark bars once their block is visible.
      entry.target.querySelectorAll(".bench-bar-fill").forEach((bar) => {
        bar.style.width = `${bar.dataset.width}%`;
      });

      observer.unobserve(entry.target);
    });
  },
  { threshold: 0.15 },
);

document.querySelectorAll(".reveal").forEach((el) => observer.observe(el));

// ── Command reference switcher ───────────────────────────────
function showCmd(id, el) {
  const detail = document.getElementById(`cmd-${id}`);
  if (!detail) return;

  document
    .querySelectorAll(".cmd-detail")
    .forEach((d) => d.classList.remove("active"));
  document
    .querySelectorAll(".cmd-list-item")
    .forEach((i) => i.classList.remove("active"));

  detail.classList.add("active");

  const item = el || document.querySelector(`.cmd-list-item[data-cmd="${id}"]`);
  if (item) item.classList.add("active");
}

// ── Copy buttons ─────────────────────────────────────────────
function copyCode(btn, text) {
  const done = () => {
    const original = btn.textContent;
    btn.textContent = "copied!";
    btn.classList.add("copied");
    setTimeout(() => {
      btn.textContent = original;
      btn.classList.remove("copied");
    }, 1500);
  };

  if (navigator.clipboard && navigator.clipboard.writeText) {
    navigator.clipboard
      .writeText(text)
      .then(done)
      .catch(() => {});
  } else {
    // Fallback for non-secure contexts.
    const area = document.createElement("textarea");
    area.value = text;
    area.style.position = "fixed";
    area.style.opacity = "0";
    document.body.appendChild(area);
    area.select();
    document.execCommand("copy");
    document.body.removeChild(area);
    done();
  }
}

// ── Navbar border on scroll ──────────────────────────────────
const navbar = document.getElementById("navbar");
const setNavBorder = () => {
  navbar.style.borderBottomColor =
    window.scrollY > 20 ? "rgba(255,255,255,0.1)" : "var(--border)";
};
window.addEventListener("scroll", setNavBorder, { passive: true });
setNavBorder();
