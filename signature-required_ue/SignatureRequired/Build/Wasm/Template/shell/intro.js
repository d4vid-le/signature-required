// Signature Required - web loading cover (Unreal Wasm intro-shell slot).
// Shows the front hero view of the rider while the engine boots, driven by the engine's own
// boot progress, then hands over to the live in-game intro camera (front view -> chase view).
(function () {
  var CSS = [
    '.ss-root{position:absolute;inset:0;overflow:hidden;background:#0f1218;color:#fff;',
    '  font-family:system-ui,-apple-system,"Segoe UI",sans-serif;opacity:1;transition:opacity .35s ease}',
    '.ss-root.ss-ready{opacity:0}',
    '.ss-photo{position:absolute;inset:0;width:100%;height:100%;object-fit:cover;object-position:50% 36%;',
    '  transform:scale(1.04);animation:ss-drift 12s ease-out both}',
    '@keyframes ss-drift{from{transform:scale(1.12)}to{transform:scale(1.04)}}',
    '.ss-shade{position:absolute;inset:0;background:linear-gradient(180deg,rgba(6,9,14,0) 50%,rgba(6,9,14,.8) 100%)}',
    '.ss-brand{position:absolute;left:clamp(18px,3.6vw,64px);bottom:clamp(22px,6vh,64px);',
    '  display:flex;flex-direction:column;gap:.3em;text-shadow:0 2px 18px rgba(0,0,0,.6)}',
    '.ss-kicker{font-size:clamp(11px,1.05vw,15px);letter-spacing:.38em;text-transform:uppercase;color:#f0b429;font-weight:700}',
    '.ss-title{font-size:clamp(26px,4.2vw,68px);font-weight:800;letter-spacing:.02em;line-height:.95;text-transform:uppercase}',
    '.ss-title span{display:block;font-weight:300;letter-spacing:.18em;font-size:.58em}',
    '.ss-sub{font-size:clamp(11px,1.05vw,16px);letter-spacing:.24em;text-transform:uppercase;color:rgba(255,255,255,.72)}',
    '.ss-load{position:absolute;right:clamp(18px,3.6vw,64px);bottom:clamp(22px,6vh,64px);display:flex;flex-direction:column;',
    '  align-items:flex-end;gap:8px;font-size:11px;letter-spacing:.18em;text-transform:uppercase;color:rgba(255,255,255,.72);',
    '  text-shadow:0 1px 8px rgba(0,0,0,.65)}',
    '.ss-bar{width:min(30vw,340px);height:5px;border-radius:99px;background:rgba(255,255,255,.2);overflow:hidden}',
    '.ss-bar i{display:block;height:100%;width:6%;background:#f0b429;border-radius:99px;transition:width .25s ease}',
    '.ss-load-text{max-width:min(40vw,360px);text-align:right}',
    '@media (max-width:720px){',
    '  .ss-brand{bottom:calc(clamp(22px,6vh,64px) + 54px)}',
    '  .ss-load{left:clamp(18px,3.6vw,64px);right:auto;align-items:flex-start}',
    '  .ss-bar{width:56vw} .ss-load-text{text-align:left}',
    '}',
    '@media (prefers-reduced-motion: reduce){.ss-photo{animation:none}}'
  ].join('\n');

  function installStyle() {
    if (document.getElementById('ss-style')) return;
    var st = document.createElement('style');
    st.id = 'ss-style';
    st.textContent = CSS;
    document.head.appendChild(st);
  }

  function build(container) {
    installStyle();
    container.innerHTML = '';
    var root = document.createElement('div');
    root.className = 'ss-root';
    root.innerHTML =
      '<img class="ss-photo" src="shell/front-view.jpg" alt="">' +
      '<div class="ss-shade"></div>' +
      '<div class="ss-brand">' +
        '<span class="ss-kicker">dblab</span>' +
        '<span class="ss-title">Signature<span>Required</span></span>' +
        '<span class="ss-sub">fixed-gear courier</span>' +
      '</div>' +
      '<div class="ss-load">' +
        '<div class="ss-bar"><i id="ss-bar-fill"></i></div>' +
        '<span class="ss-load-text" id="ss-load-text">Loading</span>' +
      '</div>';
    container.appendChild(root);

    // mirror the engine's hidden loader (#bar width / #progress-text) into our own bar
    var fill = root.querySelector('#ss-bar-fill');
    var text = root.querySelector('#ss-load-text');
    var timer = setInterval(function () {
      var bar = document.getElementById('bar');
      var pt = document.getElementById('progress-text');
      var w = bar ? bar.style.width : '';
      if (w) fill.style.width = w;
      var msg = pt ? (pt.textContent || '').trim() : '';
      if (msg) text.textContent = msg.length > 48 ? msg.slice(0, 48) + '...' : msg;
    }, 150);
    root.__timer = timer;
  }

  if (!window.ue || !window.ue.shell) return;
  window.ue.shell.register({
    hideLoader: true,
    show: function (container) { build(container); },
    handoff: function () {
      var root = document.querySelector('.ss-root');
      if (root) {
        root.classList.add('ss-ready');
        if (root.__timer) clearInterval(root.__timer);
      }
      return new Promise(function (resolve) { setTimeout(resolve, 450); });
    }
  });
})();
