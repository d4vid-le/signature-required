// Signature Required - web start gate (Unreal Wasm intro-shell slot).
// Black title card -> controls panel animates in top-left -> waits for SPACE -> "SIGNED" -> game begins.
// The overlay lives on <body> (not inside the engine cover) so it survives the engine cover lifting.
(function () {
  var GOLD = '#f0b429';
  var CSS = [
    '.ss-gate{position:fixed;inset:0;z-index:2147483000;background:#040507;color:#f4f1ea;overflow:hidden;',
    '  font-family:"Helvetica Neue",Helvetica,Arial,sans-serif;cursor:default;opacity:1;transition:opacity .55s ease;',
    '  -webkit-user-select:none;user-select:none}',
    '.ss-gate *{box-sizing:border-box}',
    '.ss-gate.ss-leaving{opacity:0}',
    '.ss-backdrop{position:absolute;inset:0;background:',
    '  radial-gradient(ellipse 70% 55% at 58% 48%,rgba(240,180,41,.07),transparent 62%),',
    '  radial-gradient(ellipse 80% 70% at 50% 110%,rgba(255,255,255,.045),transparent 60%),#040507}',
    '.ss-grid{position:absolute;inset:0;opacity:.055;background-image:linear-gradient(rgba(255,255,255,.7) 1px,transparent 1px),',
    '  linear-gradient(90deg,rgba(255,255,255,.7) 1px,transparent 1px);background-size:72px 72px;',
    '  -webkit-mask-image:radial-gradient(ellipse at 55% 50%,#000 20%,transparent 74%);mask-image:radial-gradient(ellipse at 55% 50%,#000 20%,transparent 74%)}',
    '.ss-corner{position:absolute;right:clamp(20px,3.2vw,56px);top:clamp(22px,4vh,48px);text-align:right;',
    '  font-size:10px;letter-spacing:.24em;text-transform:uppercase;color:rgba(244,241,234,.42);line-height:1.7}',
    '.ss-corner b{display:block;color:rgba(244,241,234,.74);font-weight:700}',
    // ---------------- controls (top-left)
    '.ss-controls{position:absolute;left:clamp(20px,3.2vw,56px);top:clamp(22px,4vh,48px);width:min(318px,36vw);',
    '  padding-left:16px;border-left:2px solid ' + GOLD + ';opacity:0;transform:translateX(-18px);',
    '  transition:opacity .7s ease .72s,transform .7s cubic-bezier(.2,.8,.2,1) .72s}',
    '.ss-live .ss-controls{opacity:1;transform:none}',
    '.ss-controls-head{font-size:9px;font-weight:800;letter-spacing:.3em;color:' + GOLD + ';margin-bottom:13px}',
    '.ss-controls-head span{color:rgba(244,241,234,.4);font-weight:500;margin-left:8px}',
    '.ss-rows{list-style:none;margin:0;padding:0;display:flex;flex-direction:column;gap:7px}',
    '.ss-row{display:flex;align-items:center;gap:11px;min-height:26px;opacity:0;transform:translateY(7px)}',
    '.ss-live .ss-row{animation:ss-row .42s cubic-bezier(.2,.8,.2,1) both;animation-delay:calc(.95s + var(--i) * .075s)}',
    '@keyframes ss-row{to{opacity:1;transform:none}}',
    '.ss-keys{display:flex;gap:4px;flex:0 0 auto;min-width:80px}',
    '.ss-key{display:inline-flex;align-items:center;justify-content:center;height:23px;min-width:23px;padding:0 6px;',
    '  border:1px solid rgba(244,241,234,.34);border-bottom-color:rgba(244,241,234,.55);border-radius:4px;',
    '  font:700 10px/1 "Helvetica Neue",Helvetica,Arial,sans-serif;letter-spacing:.06em;color:rgba(244,241,234,.9);',
    '  background:linear-gradient(180deg,rgba(255,255,255,.075),rgba(255,255,255,.015));white-space:nowrap}',
    '.ss-controls .ss-key{transition:border-color .2s ease,color .2s ease,box-shadow .2s ease}',
    '.ss-controls .ss-key.ss-lit{border-color:' + GOLD + ';color:' + GOLD + ';box-shadow:0 0 14px rgba(240,180,41,.2)}',
    '.ss-copy{font-size:10.5px;letter-spacing:.11em;text-transform:uppercase;color:rgba(244,241,234,.62);line-height:1.35}',
    '.ss-copy b{color:rgba(244,241,234,.94);font-weight:600}',
    '.ss-alt{font-size:8.5px;letter-spacing:.16em;text-transform:uppercase;color:rgba(244,241,234,.3);margin-top:12px}',
    // ---------------- centre title
    '.ss-center{position:absolute;left:50%;top:52%;transform:translate(-50%,-50%);width:min(1040px,90vw);text-align:center;',
    '  pointer-events:none}',
    '.ss-kicker{font-size:clamp(9px,0.82vw,12px);font-weight:700;letter-spacing:.46em;text-transform:uppercase;',
    '  color:rgba(244,241,234,.56);margin-bottom:clamp(12px,2vh,22px);padding-left:.46em;opacity:0;',
    '  animation:ss-in .8s ease .15s both}',
    '.ss-kicker b{color:' + GOLD + '}',
    '.ss-title{margin:0;font-weight:900;font-stretch:condensed;line-height:.82;letter-spacing:-.015em;text-transform:uppercase;',
    '  font-size:clamp(54px,9.4vw,142px);text-shadow:0 18px 60px rgba(0,0,0,.7)}',
    '.ss-title span{display:block;opacity:0;transform:translateY(26px);animation:ss-rise .85s cubic-bezier(.16,.84,.24,1) both}',
    '.ss-title span:nth-child(1){animation-delay:.22s}',
    '.ss-title span:nth-child(2){animation-delay:.36s;color:' + GOLD + '}',
    '.ss-rule{width:min(420px,54%);height:1px;margin:clamp(15px,2.6vh,26px) auto 0;background:linear-gradient(90deg,transparent,rgba(244,241,234,.58),transparent);',
    '  transform:scaleX(0);animation:ss-rule .9s cubic-bezier(.2,.8,.2,1) .62s both}',
    '.ss-tagline{margin:clamp(11px,1.8vh,18px) 0 0;font-size:clamp(9px,0.86vw,12px);letter-spacing:.34em;text-transform:uppercase;',
    '  color:rgba(244,241,234,.44);padding-left:.34em;opacity:0;animation:ss-in .8s ease .78s both}',
    '.ss-signature{position:absolute;left:50%;bottom:clamp(-78px,-7vh,-46px);width:min(430px,46vw);height:70px;transform:translateX(-50%);',
    '  overflow:visible;pointer-events:none}',
    '.ss-signature path{fill:none;stroke:' + GOLD + ';stroke-width:2.2;stroke-linecap:round;stroke-linejoin:round;',
    '  stroke-dasharray:660;stroke-dashoffset:660}',
    '.ss-signed .ss-signature path{animation:ss-sign .7s cubic-bezier(.3,.1,.25,1) .05s both}',
    '.ss-signed .ss-signature path:nth-child(2){animation-delay:.18s}',
    '@keyframes ss-in{from{opacity:0}to{opacity:1}}',
    '@keyframes ss-rise{from{opacity:0;transform:translateY(26px)}to{opacity:1;transform:none}}',
    '@keyframes ss-rule{to{transform:scaleX(1)}}',
    '@keyframes ss-sign{to{stroke-dashoffset:0}}',
    // ---------------- footer / loading / press / signed
    '.ss-footer{position:absolute;left:50%;bottom:clamp(24px,5.2vh,58px);transform:translateX(-50%);width:min(440px,82vw);',
    '  height:88px;text-align:center;pointer-events:none}',
    '.ss-stage{position:absolute;inset:0;display:flex;flex-direction:column;align-items:center;justify-content:flex-end;gap:11px;',
    '  transition:opacity .35s ease,transform .45s cubic-bezier(.2,.8,.2,1);opacity:0;transform:translateY(8px);visibility:hidden}',
    '.ss-loading .ss-footer .ss-loading{opacity:1;transform:none;visibility:visible}',
    '.ss-ready .ss-footer .ss-ready-hint{opacity:1;transform:none;visibility:visible}',
    '.ss-signed .ss-footer .ss-signed-mark{opacity:1;transform:none;visibility:visible}',
    '.ss-load-meta{width:min(300px,64vw);display:flex;justify-content:space-between;font-size:9px;letter-spacing:.26em;',
    '  text-transform:uppercase;color:rgba(244,241,234,.42)}',
    '.ss-load-track{width:min(300px,64vw);height:1px;background:rgba(244,241,234,.16);overflow:hidden}',
    '.ss-load-track i{display:block;height:100%;width:3%;background:' + GOLD + ';transition:width .25s ease}',
    '.ss-ready-hint{flex-direction:row!important;align-items:center!important;justify-content:center!important;gap:14px!important;',
    '  pointer-events:auto;cursor:pointer;padding:10px 18px}',
    '.ss-ready-hint .ss-label{font-size:11px;font-weight:700;letter-spacing:.3em;text-transform:uppercase;color:rgba(244,241,234,.82)}',
    '.ss-return{display:inline-flex;align-items:center;justify-content:center;height:38px;padding:0 17px;border:1px solid ' + GOLD + ';',
    '  border-radius:6px;background:rgba(240,180,41,.1);color:' + GOLD + ';font:800 12px/1 "Helvetica Neue",Helvetica,Arial,sans-serif;',
    '  letter-spacing:.18em;box-shadow:0 0 0 0 rgba(240,180,41,.35);animation:ss-pulse 1.9s ease-in-out infinite}',
    '@keyframes ss-pulse{0%,100%{box-shadow:0 0 0 0 rgba(240,180,41,.32)}50%{box-shadow:0 0 0 9px rgba(240,180,41,0)}}',
    '.ss-signed .ss-return{animation:none}',
    '.ss-signed-mark{justify-content:center!important;gap:7px!important}',
    '.ss-signed-word{font-size:clamp(30px,3.4vw,46px);font-weight:900;font-stretch:condensed;letter-spacing:.13em;line-height:1;',
    '  color:' + GOLD + ';text-transform:uppercase;text-shadow:0 0 34px rgba(240,180,41,.3);animation:ss-stamp .4s cubic-bezier(.2,1.4,.4,1) both}',
    '.ss-signed-sub{font-size:9px;font-weight:700;letter-spacing:.34em;text-transform:uppercase;color:rgba(244,241,234,.48);',
    '  animation:ss-in .4s ease .22s both}',
    '@keyframes ss-stamp{from{opacity:0;transform:scale(1.28)}to{opacity:1;transform:scale(1)}}',
    '.ss-hint{position:absolute;left:clamp(20px,3.2vw,56px);bottom:clamp(24px,4.6vh,48px);font-size:9px;letter-spacing:.2em;',
    '  text-transform:uppercase;color:rgba(244,241,234,.25)}',
    '@media (max-width:900px){.ss-controls{width:250px;padding-left:12px}.ss-keys{min-width:68px}.ss-copy{font-size:9.5px}',
    '  .ss-key{height:21px;min-width:21px;padding:0 5px;font-size:9px}.ss-center{top:57%}.ss-hint,.ss-corner{display:none}}',
    '@media (max-height:760px){.ss-center{top:54%}.ss-title{font-size:clamp(46px,7.6vw,102px)}.ss-tagline{margin-top:10px}',
    '  .ss-controls{top:20px}.ss-row{min-height:23px;gap:5px}.ss-controls-head{margin-bottom:8px}.ss-footer{bottom:20px}}',
    '@media (prefers-reduced-motion:reduce){.ss-gate *{animation-duration:.01ms!important;animation-delay:0s!important;',
    '  transition-duration:.01ms!important;transition-delay:0s!important}.ss-signature path{stroke-dashoffset:0!important}}'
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
    var old = document.querySelector('.ss-gate');
    if (old && old.parentNode) old.parentNode.removeChild(old);

    var root = document.createElement('div');
    root.className = 'ss-gate ss-loading';
    root.id = 'ss-gate';
    root.tabIndex = -1;
    root.setAttribute('role', 'dialog');
    root.setAttribute('aria-modal', 'true');
    root.setAttribute('aria-label', 'Signature Required - start screen');
    root.innerHTML = [
      '<div class="ss-backdrop"></div><div class="ss-grid"></div>',
      '<div class="ss-corner"><b>DBLAB // Courier Dispatch</b>Fixed-gear city run<br>WebGPU Build</div>',
      '<aside class="ss-controls" aria-label="Controls">',
      '  <div class="ss-controls-head">Courier Controls <span>// Field Card</span></div>',
      '  <ul class="ss-rows">',
      '    <li class="ss-row" style="--i:0"><span class="ss-keys"><span class="ss-key">W</span><span class="ss-key">S</span></span><span class="ss-copy"><b>Pedal</b> / Brake &middot; Reverse</span></li>',
      '    <li class="ss-row" style="--i:1"><span class="ss-keys"><span class="ss-key">A</span><span class="ss-key">D</span></span><span class="ss-copy"><b>Steer</b> &middot; Lean into turns</span></li>',
      '    <li class="ss-row" style="--i:2"><span class="ss-keys"><span class="ss-key">SPACE</span></span><span class="ss-copy"><b>Hold</b> Skid &middot; <b>&times;2</b> Hop</span></li>',
      '    <li class="ss-row" style="--i:3"><span class="ss-keys"><span class="ss-key">R</span></span><span class="ss-copy"><b>Reset</b> &middot; Return to spawn</span></li>',
      '  </ul>',
      '  <div class="ss-alt">Shift / X / MMB &mdash; Skid &nbsp;&middot;&nbsp; T &mdash; Telemetry</div>',
      '</aside>',
      '<main class="ss-center">',
      '  <div class="ss-kicker"><b>Dblab</b> presents &nbsp;//&nbsp; Courier Dispatch 05</div>',
      '  <h1 class="ss-title"><span>Signature</span><span>Required</span></h1>',
      '  <div class="ss-rule"></div>',
      '  <p class="ss-tagline">A fixed-gear run through the five loops</p>',
      '  <svg class="ss-signature" viewBox="0 0 430 70" aria-hidden="true">',
      '    <path d="M14 50 C38 12 58 58 78 30 C90 14 96 48 110 44 C120 41 118 24 132 29 C150 36 160 52 178 26 C191 8 196 48 210 44 C228 38 236 26 252 36 C270 47 285 38 300 26 C318 12 335 46 352 34 C371 21 389 30 418 19"/>',
      '    <path d="M150 55 C205 48 260 58 324 49 C355 45 382 49 408 41"/>',
      '  </svg>',
      '</main>',
      '<footer class="ss-footer">',
      '  <div class="ss-stage ss-loading">',
      '    <div class="ss-load-meta"><span>Dispatch link</span><span id="ss-load-pct">0%</span></div>',
      '    <div class="ss-load-track"><i id="ss-bar-fill"></i></div>',
      '  </div>',
      '  <div class="ss-stage ss-ready-hint" id="ss-ready-hint" role="button" aria-label="Press Space to start">',
      '    <span class="ss-label">Press</span><span class="ss-return">SPACE</span><span class="ss-label">to start</span>',
      '  </div>',
      '  <div class="ss-stage ss-signed-mark" aria-live="polite">',
      '    <span class="ss-signed-word">Signed</span><span class="ss-signed-sub">Dispatch confirmed &mdash; ride safe</span>',
      '  </div>',
      '</footer>',
      '<div class="ss-hint">Space signs for the run</div>'
    ].join('');
    document.body.appendChild(root);

    window.__srGateShell = true;
    window.__srGateReady = false;
    window.__srGateStart = false;

    var fill = root.querySelector('#ss-bar-fill');
    var pct = root.querySelector('#ss-load-pct');
    var timer = setInterval(function () {
      var bar = document.getElementById('bar');
      var w = bar ? parseFloat(bar.style.width) : NaN;
      if (!isNaN(w)) {
        var clamped = Math.max(3, Math.min(100, w));
        fill.style.width = clamped + '%';
        pct.textContent = Math.round(clamped) + '%';
      }
    }, 120);

    var state = 'loading';
    var gameplayKeys = ['KeyW', 'KeyA', 'KeyS', 'KeyD', 'KeyQ', 'KeyC', 'KeyR', 'KeyT', 'KeyX', 'Space',
      'ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight', 'ShiftLeft', 'ShiftRight'];
    function onKey(e) {
      var isStart = e.code === 'Space' || e.key === ' ' || e.key === 'Spacebar';
      if (state === 'done') return;
      if (state === 'ready') {
        if (isStart) {
          e.preventDefault();
          e.stopImmediatePropagation();
          if (!e.repeat) sign();
          return;
        }
        if (gameplayKeys.indexOf(e.code) >= 0) { e.preventDefault(); e.stopImmediatePropagation(); }
        return;
      }
      // Loading and the SIGNED stamp: swallow Space so it cannot reach the game early.
      if (isStart) { e.preventDefault(); e.stopImmediatePropagation(); return; }
      // Keep gameplay keys from leaking before the fade starts.
      if (state === 'loading' || state === 'signed') {
        if (gameplayKeys.indexOf(e.code) >= 0) { e.preventDefault(); e.stopImmediatePropagation(); }
      }
    }
    window.addEventListener('keydown', onKey, true);

    var finished = false;
    function sign() {
      if (state !== 'ready' || finished) return;
      finished = true;
      state = 'signed';
      window.__srGateStart = true;
      root.classList.remove('ss-ready');
      root.classList.add('ss-signed');
      try {
        if (window.Module && Module.ueWebPage && typeof Module.ueWebPage.lock === 'function') Module.ueWebPage.lock();
      } catch (err) { /* pointer lock is optional */ }
      // Let the SIGNED stamp read, then reveal the live intro camera underneath.
      setTimeout(function () { state = 'leaving'; root.classList.add('ss-leaving'); }, 900);
      setTimeout(function () {
        state = 'done';
        window.removeEventListener('keydown', onKey, true);
        window.__srGateActive = false;
        root.classList.add('ss-gone');
        root.style.pointerEvents = 'none';
        setTimeout(function () { if (root.parentNode) root.parentNode.removeChild(root); }, 650);
      }, 1500);
    }

    var readyHint = root.querySelector('#ss-ready-hint');
    readyHint.addEventListener('click', function (e) { e.stopPropagation(); sign(); });

    root.__setReady = function () {
      if (state !== 'loading') return;
      state = 'ready';
      window.__srGateReady = true;
      clearInterval(timer);
      fill.style.width = '100%';
      pct.textContent = '100%';
      root.classList.remove('ss-loading');
      root.classList.add('ss-ready');
      readyHint.focus && readyHint.focus();
    };
    window.__srGateActive = true;

    requestAnimationFrame(function () {
      root.classList.add('ss-live');
      try { root.focus({ preventScroll: true }); } catch (e) {}
    });
  }

  if (!window.ue || !window.ue.shell) return;
  window.ue.shell.register({
    hideLoader: true,
    show: function (container) { build(container); },
    handoff: function () {
      var root = document.querySelector('.ss-gate');
      if (root && root.__setReady) root.__setReady();
      // Resolve quickly so the engine cover lifts underneath our still-opaque gate; the gate then waits for Space.
      return new Promise(function (resolve) { setTimeout(resolve, 140); });
    }
  });
})();
