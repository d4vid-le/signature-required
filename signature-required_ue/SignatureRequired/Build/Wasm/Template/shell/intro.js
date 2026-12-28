// Signature Required - web start gate + mobile shell (Unreal Wasm intro-shell slot).
// Desktop: black title card -> controls panel animates in top-left -> SPACE / click -> SIGNED -> ride.
// Touch: landscape-only gate with a touch field card, optional tilt steering (permission requested
// inside the tap on iOS), TAP TO START; safe-area + orientation + sensor state is pushed to the game.
(function () {
  var GOLD = '#f0b429';
  var UA = navigator.userAgent || '';
  var IS_IOS = /iPhone|iPad|iPod/.test(UA) || (/Macintosh/.test(UA) && navigator.maxTouchPoints > 1);
  var HAS_COARSE = !!(window.matchMedia && window.matchMedia('(pointer: coarse)').matches);
  var IS_TOUCH = (navigator.maxTouchPoints > 0 && (HAS_COARSE || IS_IOS)) || HAS_COARSE;
  if (IS_TOUCH) {
    try { document.documentElement.classList.add('sr-touch'); } catch (e) {}
  }

  // ---------------------------------------------------------------------------------------------
  // GA4 analytics (main DBLAB property, G-7QESFXM7DF): page view + time-in-play + run outcomes
  // ---------------------------------------------------------------------------------------------
  var PLAY_HEARTBEAT_MS = 30000;
  var playStartedAt = 0;
  var playActiveMs = 0;
  var playLastTick = 0;
  var playVisible = !document.hidden;
  var playEnded = false;
  var playHeartbeatTimer = 0;
  var readyTracked = false;

  function trackEvent(name, params) {
    try {
      if (window.__srAnalyticsEnabled === false) return;
      var payload = params || {};
      if (typeof window.gtag === 'function') {
        window.gtag('event', name, payload);
      } else if (window.dataLayer && typeof window.dataLayer.push === 'function') {
        var q = { event: name };
        for (var k in payload) if (Object.prototype.hasOwnProperty.call(payload, k)) q[k] = payload[k];
        window.dataLayer.push(q);
      }
    } catch (e) {}
  }

  function playElapsedSeconds() {
    return playStartedAt ? Math.max(0, Math.round((Date.now() - playStartedAt) / 1000)) : 0;
  }
  function accumulatePlay() {
    if (!playStartedAt || !playVisible) return;
    var now = Date.now();
    if (now > playLastTick) playActiveMs += now - playLastTick;
    playLastTick = now;
  }
  function playMetrics() {
    return {
      play_seconds: Math.max(0, Math.round(playActiveMs / 1000)),
      total_seconds: playElapsedSeconds()
    };
  }
  function beginPlayClock(entry) {
    if (playStartedAt) return;
    playStartedAt = Date.now();
    playLastTick = playStartedAt;
    playActiveMs = 0;
    playVisible = !document.hidden;
    playEnded = false;
    var params = playMetrics();
    params.entry = entry || (IS_TOUCH ? 'touch' : 'keyboard');
    trackEvent('game_start', params);
    if (playHeartbeatTimer) clearInterval(playHeartbeatTimer);
    playHeartbeatTimer = setInterval(function () {
      if (!playStartedAt || playEnded) return;
      accumulatePlay();
      if (playVisible) trackEvent('play_progress', playMetrics());
    }, PLAY_HEARTBEAT_MS);
  }
  function pausePlayClock(reason) {
    if (!playStartedAt || playEnded) return;
    accumulatePlay();
    playVisible = false;
    var params = playMetrics();
    params.reason = reason || 'hidden';
    trackEvent('play_pause', params);
  }
  function resumePlayClock() {
    if (!playStartedAt || playEnded) return;
    playVisible = true;
    playLastTick = Date.now();
    trackEvent('play_resume', playMetrics());
  }
  function endPlayClock(reason) {
    if (!playStartedAt || playEnded) return;
    accumulatePlay();
    playEnded = true;
    var params = playMetrics();
    params.reason = reason || 'pagehide';
    trackEvent('play_end', params);
    if (playHeartbeatTimer) { clearInterval(playHeartbeatTimer); playHeartbeatTimer = 0; }
  }

  // Wasm -> JS bridge for gameplay results (numeric args only; named here for gtag)
  window.__srTrack = trackEvent;
  window.__srTrackRunEnd = function (outcomeCode, seconds, score, rings, goal, trickRings, bestCombo) {
    var outcomes = ['win', 'busted', 'wrecked', 'headon'];
    trackEvent('run_complete', {
      outcome: outcomes[outcomeCode] || 'unknown',
      run_seconds: Math.max(0, Math.round(Number(seconds) || 0)),
      score: Math.max(0, Math.round(Number(score) || 0)),
      rings: Math.max(0, Math.round(Number(rings) || 0)),
      rings_goal: Math.max(0, Math.round(Number(goal) || 0)),
      trick_rings: Math.max(0, Math.round(Number(trickRings) || 0)),
      best_combo: Math.round((Number(bestCombo) || 0) * 100) / 100
    });
  };

  // ---------------------------------------------------------------------------------------------
  // page -> Wasm bridge (Emscripten exports appear on window.Module after the module is linked)
  // ---------------------------------------------------------------------------------------------
  function callExport(name, args) {
    try {
      var m = window.Module;
      if (!m || typeof m[name] !== 'function') return false;
      m[name].apply(m, args);
      return true;
    } catch (e) {
      return false;
    }
  }

  var TILT = { OFF: 0, WAITING: 1, ACTIVE: 2, UNAVAILABLE: 3, DENIED: 4 };
  var tiltStatus = TILT.OFF;
  var tiltListening = false;
  var tiltDenied = false;
  var tiltPref = false;
  try { tiltPref = window.localStorage && localStorage.getItem('sr.tilt') === '1'; } catch (e) { tiltPref = false; }
  var tiltBeta = 0, tiltGamma = 0, tiltGotEvent = false;
  var tiltWatchdog = 0, tiltHeartbeat = 0;
  var tiltSupported = typeof window.DeviceOrientationEvent !== 'undefined';
  var TILT_PERM = tiltSupported && typeof window.DeviceOrientationEvent.requestPermission === 'function';

  function tiltAngle() {
    try {
      if (window.screen && screen.orientation && typeof screen.orientation.angle === 'number') return screen.orientation.angle;
      if (typeof window.orientation === 'number') return ((window.orientation % 360) + 360) % 360;
    } catch (e) {}
    return 0;
  }

  function saveTiltPref(on) {
    tiltPref = !!on;
    try { if (window.localStorage) localStorage.setItem('sr.tilt', tiltPref ? '1' : '0'); } catch (e) {}
  }

  function pushTilt() {
    if (tiltStatus !== TILT.ACTIVE && tiltStatus !== TILT.WAITING) return;
    callExport('_SignatureMobile_SetTilt', [tiltBeta, tiltGamma, tiltAngle(), tiltStatus]);
  }

  function onDeviceOrientation(e) {
    if (!tiltListening) return;
    if (typeof e.beta !== 'number' || typeof e.gamma !== 'number' || isNaN(e.beta) || isNaN(e.gamma)) return;
    tiltBeta = e.beta;
    tiltGamma = e.gamma;
    if (!tiltGotEvent) {
      tiltGotEvent = true;
      if (tiltWatchdog) { clearTimeout(tiltWatchdog); tiltWatchdog = 0; }
      tiltStatus = TILT.ACTIVE;
      updateTiltButton();
      pushState();
    }
    pushTilt();
  }

  function startTiltListening(fromGesture) {
    if (!tiltSupported) { markTiltUnavailable(); return; }
    tiltListening = true;
    tiltGotEvent = false;
    tiltStatus = TILT.WAITING;
    tiltDenied = false;
    saveTiltPref(true);
    window.addEventListener('deviceorientation', onDeviceOrientation, true);
    try {
      if (typeof window.DeviceOrientationEvent.requestPermission === 'function' && !fromGesture) {
        // should not happen: permission-capable browsers only enter listening from a tap
      }
    } catch (e) {}
    if (tiltWatchdog) clearTimeout(tiltWatchdog);
    tiltWatchdog = setTimeout(function () {
      tiltWatchdog = 0;
      if (tiltListening && !tiltGotEvent) {
        stopTiltListening(TILT.UNAVAILABLE, true);
      }
    }, 2000);
    if (!tiltHeartbeat) {
      tiltHeartbeat = setInterval(function () { pushTilt(); }, 100);
    }
    updateTiltButton();
    pushState();
    pushTilt();
  }

  function stopTiltListening(newStatus, clearPref) {
    if (tiltWatchdog) { clearTimeout(tiltWatchdog); tiltWatchdog = 0; }
    if (tiltListening) {
      try { window.removeEventListener('deviceorientation', onDeviceOrientation, true); } catch (e) {}
    }
    tiltListening = false;
    tiltGotEvent = false;
    if (newStatus !== undefined) tiltStatus = newStatus;
    if (clearPref) saveTiltPref(false);
    updateTiltButton();
    pushState();
  }

  function markTiltUnavailable() {
    tiltDenied = true;
    stopTiltListening(TILT.UNAVAILABLE, true);
  }

  function markTiltDenied() {
    tiltDenied = true;
    stopTiltListening(TILT.DENIED, true);
  }

  /** Must be called directly inside a user gesture: requestPermission is synchronous to that tap. */
  function enableTiltFromGesture() {
    if (!tiltSupported) {
      markTiltUnavailable();
      return Promise.resolve(false);
    }
    if (tiltListening) {
      if (tiltStatus === TILT.WAITING && tiltGotEvent) tiltStatus = TILT.ACTIVE;
      return Promise.resolve(true);
    }
    if (TILT_PERM) {
      var permPromise;
      try {
        permPromise = window.DeviceOrientationEvent.requestPermission();
      } catch (err) {
        markTiltDenied();
        return Promise.resolve(false);
      }
      return Promise.resolve(permPromise).then(function (result) {
        if (result === 'granted') {
          startTiltListening(true);
          return true;
        }
        markTiltDenied();
        return false;
      }, function () {
        markTiltDenied();
        return false;
      });
    }
    startTiltListening(true);
    return Promise.resolve(true);
  }

  function tiltStatusLabel() {
    if (!tiltSupported) return 'UNAVAILABLE';
    if (tiltStatus === TILT.WAITING) return 'SEARCHING';
    if (tiltStatus === TILT.ACTIVE) return 'ON';
    if (tiltStatus === TILT.DENIED) return 'BLOCKED';
    if (tiltStatus === TILT.UNAVAILABLE) return 'UNAVAILABLE';
    if (TILT_PERM && tiltPref) return 'TAP TO ALLOW';
    return 'OFF';
  }

  function updateTiltButton() {
    var b = document.getElementById('ss-tilt');
    if (!b) return;
    var on = tiltListening || tiltStatus === TILT.ACTIVE || tiltStatus === TILT.WAITING;
    b.classList.toggle('ss-on', on);
    b.innerHTML = 'Tilt steering <b>' + tiltStatusLabel() + '</b>';
  }

  // ---------------------------------------------------------------------------------------------
  // viewport state: touch, portrait, hidden, safe-area insets, DPR-independent CSS size
  // ---------------------------------------------------------------------------------------------
  var safeProbe = null;
  var lastPortrait = false;
  var hasSigned = false;
  var signedAt = 0;
  var pendingPauses = 0;

  function ensureProbe() {
    if (safeProbe && safeProbe.parentNode) return safeProbe;
    safeProbe = document.createElement('div');
    safeProbe.setAttribute('aria-hidden', 'true');
    safeProbe.style.cssText = 'position:fixed;left:0;top:0;width:0;height:0;visibility:hidden;pointer-events:none;box-sizing:border-box;' +
      'padding:env(safe-area-inset-top) env(safe-area-inset-right) env(safe-area-inset-bottom) env(safe-area-inset-left);';
    var host = document.body || document.documentElement;
    if (host) host.appendChild(safeProbe);
    return safeProbe;
  }

  function readSafeArea() {
    var out = { l: 0, t: 0, r: 0, b: 0 };
    try {
      var p = ensureProbe();
      if (p && window.getComputedStyle) {
        var cs = getComputedStyle(p);
        out.t = parseFloat(cs.paddingTop) || 0;
        out.r = parseFloat(cs.paddingRight) || 0;
        out.b = parseFloat(cs.paddingBottom) || 0;
        out.l = parseFloat(cs.paddingLeft) || 0;
      }
    } catch (e) {}
    return out;
  }

  function isPortraitNow() {
    if (!IS_TOUCH) return false;
    var w = window.innerWidth || 0, h = window.innerHeight || 0;
    return h > w && Math.min(w, h) <= 1100; // phones + 11/12.9-inch tablets in portrait
  }

  function pushState() {
    var s = readSafeArea();
    callExport('_SignatureMobile_SetState', [
      IS_TOUCH ? 1 : 0,
      lastPortrait ? 1 : 0,
      document.hidden ? 1 : 0,
      s.l, s.t, s.r, s.b,
      window.innerWidth || 0, window.innerHeight || 0,
      tiltStatus
    ]);
    // Flush pause requests made before the engine exports were linked.
    while (pendingPauses > 0) {
      if (!callExport('_SignatureMobile_RequestPause', [])) break;
      pendingPauses--;
    }
  }

  function requestPause() {
    if (!hasSigned) return;
    if (Date.now() - signedAt < 1600) return; // ignore blur caused by entering fullscreen / the gate handoff
    if (callExport('_SignatureMobile_RequestPause', [])) {
      pendingPauses = 0;
    } else if (pendingPauses < 4) {
      pendingPauses++;
    }
  }

  function refreshPortrait() {
    var p = isPortraitNow();
    if (p === lastPortrait) return;
    var was = lastPortrait;
    lastPortrait = p;
    try { if (document.body) document.body.classList.toggle('sr-portrait', p); } catch (e) {}
    if (p && !was) requestPause();
    updateTiltButton();
    pushState();
  }

  // ---------------------------------------------------------------------------------------------
  // wake lock: keep the screen on while the ride is live; release on pause / hidden
  // ---------------------------------------------------------------------------------------------
  var wakeSentinel = null;
  var wakeWanted = false;
  var ridePaused = false;
  function releaseWake() {
    wakeWanted = false;
    if (wakeSentinel) {
      try { wakeSentinel.release(); } catch (e) {}
      wakeSentinel = null;
    }
  }
  function acquireWake() {
    if (!hasSigned || document.hidden || isPortraitNow()) return;
    if (!navigator.wakeLock || typeof navigator.wakeLock.request !== 'function') return;
    wakeWanted = true;
    if (wakeSentinel) return;
    try {
      var p = navigator.wakeLock.request('screen');
      if (p && p.then) {
        p.then(function (sentinel) {
          if (!wakeWanted || document.hidden || isPortraitNow()) {
            try { sentinel.release(); } catch (e) {}
            return;
          }
          wakeSentinel = sentinel;
          sentinel.addEventListener('release', function () { if (wakeSentinel === sentinel) wakeSentinel = null; });
        }, function () { wakeSentinel = null; });
      }
    } catch (e) {}
  }

  // Called by the C++ pause menu (rare, event-driven) so the wake lock follows pause/resume.
  window.__srMobileSetPaused = function (paused) {
    ridePaused = !!paused;
    if (ridePaused) releaseWake();
    else acquireWake();
  };

  // ---------------------------------------------------------------------------------------------
  // rotate overlay (always in the DOM; body.sr-portrait shows it above gate and game)
  // ---------------------------------------------------------------------------------------------
  function installRotateOverlay() {
    if (document.getElementById('sr-rotate')) return;
    var el = document.createElement('div');
    el.id = 'sr-rotate';
    el.className = 'sr-rotate';
    el.setAttribute('role', 'alert');
    el.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><rect x="7" y="2" width="10" height="20" rx="2"></rect>' +
      '<path d="M21 9a9 9 0 0 1-3 7M18 16v-3.5M18 16h3.5"></path></svg>' +
      '<b>Turn your phone sideways</b><span>Landscape puts the controls under both thumbs. The ride is paused while you rotate.</span>';
    try { (document.body || document.documentElement).appendChild(el); } catch (e) {}
  }

  // ---------------------------------------------------------------------------------------------
  // gate CSS (desktop visuals preserved; touch section below is the phone landscape layout)
  // ---------------------------------------------------------------------------------------------
  var CSS = [
    '.ss-gate{position:fixed;inset:0;z-index:2147483000;background:#040507;color:#f4f1ea;overflow:hidden;',
    '  font-family:"Helvetica Neue",Helvetica,Arial,sans-serif;cursor:default;opacity:1;transition:opacity .55s ease;',
    '  -webkit-user-select:none;user-select:none;touch-action:none;-webkit-touch-callout:none;overscroll-behavior:none}',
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
    // ---------------- controls (top-left desktop / compact top strip touch)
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
    '.ss-credit{position:absolute;right:clamp(20px,3.2vw,56px);bottom:clamp(24px,4.6vh,48px);max-width:44vw;text-align:right;',
    '  font-size:8px;letter-spacing:.11em;line-height:1.65;text-transform:uppercase;color:rgba(244,241,234,.27)}',
    '.ss-credit b{color:rgba(244,241,234,.42);font-weight:600}',
    '@media (max-width:900px){.ss-controls{width:250px;padding-left:12px}.ss-keys{min-width:68px}.ss-copy{font-size:9.5px}',
    '  .ss-key{height:21px;min-width:21px;padding:0 5px;font-size:9px}.ss-center{top:57%}.ss-hint,.ss-corner,.ss-credit{display:none}}',
    '@media (max-height:760px){.ss-center{top:54%}.ss-title{font-size:clamp(46px,7.6vw,102px)}.ss-tagline{margin-top:10px}',
    '  .ss-controls{top:20px}.ss-row{min-height:23px;gap:5px}.ss-controls-head{margin-bottom:8px}.ss-footer{bottom:20px}}',
    // ---------------- touch gate: landscape phone layout, safe areas, real tap target
    '.ss-tilt{display:none;position:absolute;left:50%;transform:translateX(-50%);bottom:calc(82px + env(safe-area-inset-bottom));',
    '  height:36px;padding:0 18px;border:1px solid rgba(244,241,234,.28);border-radius:18px;background:rgba(10,12,16,.78);',
    '  color:rgba(244,241,234,.74);font:800 9px/1 "Helvetica Neue",Helvetica,Arial,sans-serif;letter-spacing:.17em;',
    '  text-transform:uppercase;white-space:nowrap;z-index:4;cursor:pointer;touch-action:manipulation}',
    '.ss-tilt b{color:' + GOLD + ';margin-left:8px}',
    '.ss-tilt.ss-on{border-color:' + GOLD + ';background:rgba(240,180,41,.14);color:' + GOLD + '}',
    '.ss-tilt[disabled]{opacity:.35}',
    '.ss-gate.ss-touch.ss-ready .ss-tilt{display:inline-flex;align-items:center;justify-content:center}',
    '.ss-gate.ss-touch.ss-signed .ss-tilt,.ss-gate.ss-touch.ss-leaving .ss-tilt{display:none}',
    '.ss-gate.ss-touch .ss-controls{left:50%;top:calc(10px + env(safe-area-inset-top));transform:translateX(-50%);',
    '  width:min(640px,calc(100vw - 28px - env(safe-area-inset-left) - env(safe-area-inset-right)));',
    '  padding-left:11px;border-left-width:2px;opacity:1;transition:none}',
    '.ss-gate.ss-touch.ss-live .ss-controls{opacity:1;transform:translateX(-50%)}',
    '.ss-touch .ss-controls-head{font-size:8px;letter-spacing:.22em;margin-bottom:6px}',
    '.ss-touch .ss-controls-head span{display:none}',
    '.ss-touch .ss-rows{flex-direction:row;flex-wrap:wrap;gap:3px 12px}',
    '.ss-touch .ss-row{width:calc(50% - 7px);min-height:19px;gap:6px;opacity:1;transform:none;animation:none!important}',
    '.ss-touch .ss-keys{min-width:48px;gap:3px}',
    '.ss-touch .ss-key{height:19px;min-width:19px;padding:0 5px;font-size:8.5px;border-radius:3px}',
    '.ss-touch .ss-copy{font-size:8.6px;letter-spacing:.07em;white-space:nowrap}',
    '.ss-touch .ss-alt{margin-top:5px;font-size:7px;letter-spacing:.1em}',
    '.ss-touch .ss-center{top:47%;width:calc(100vw - 24px - env(safe-area-inset-left) - env(safe-area-inset-right))}',
    '.ss-touch .ss-kicker{font-size:8px;letter-spacing:.3em;margin-bottom:7px;padding-left:.3em}',
    '.ss-touch .ss-title{font-size:clamp(38px,12.5vh,68px);line-height:.84}',
    '.ss-touch .ss-tagline{font-size:8.5px;letter-spacing:.22em;margin-top:9px;padding-left:.22em}',
    '.ss-touch .ss-signature{display:none}',
    '.ss-touch .ss-rule{margin-top:10px}',
    '.ss-touch .ss-footer{bottom:calc(14px + env(safe-area-inset-bottom));width:min(430px,calc(100vw - 32px - env(safe-area-inset-left) - env(safe-area-inset-right)));height:62px}',
    '.ss-touch .ss-load-meta,.ss-touch .ss-load-track{width:min(320px,78vw)}',
    '.ss-touch .ss-ready-hint{height:54px;padding:0;gap:0!important;width:100%}',
    '.ss-touch .ss-ready-hint .ss-label{display:none}',
    '.ss-touch .ss-return{height:54px;width:100%;font-size:13px;letter-spacing:.26em;border-radius:7px;background:rgba(240,180,41,.16)}',
    '.ss-touch .ss-signed-mark{justify-content:center!important}',
    '.ss-touch .ss-signed-word{font-size:30px}',
    '.ss-touch .ss-signed-sub{font-size:8px}',
    '.ss-touch .ss-credit,.ss-touch .ss-hint,.ss-touch .ss-corner{display:none}',
    // ---------------- portrait rotate overlay (above gate and game)
    '.sr-rotate{display:none;position:fixed;inset:0;z-index:2147483600;background:#040507;color:#f4f1ea;',
    '  align-items:center;justify-content:center;flex-direction:column;gap:16px;padding:24px;box-sizing:border-box;text-align:center;',
    '  font-family:"Helvetica Neue",Helvetica,Arial,sans-serif;touch-action:none;-webkit-user-select:none;user-select:none}',
    '.sr-rotate svg{width:68px;height:68px;stroke:' + GOLD + ';fill:none;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}',
    '.sr-rotate b{font-size:15px;letter-spacing:.18em;text-transform:uppercase}',
    '.sr-rotate span{font-size:10px;letter-spacing:.13em;text-transform:uppercase;color:rgba(244,241,234,.5);max-width:280px;line-height:1.7}',
    'body.sr-portrait .sr-rotate{display:flex}',
    '#rotate{display:none!important}',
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

  // ---------------------------------------------------------------------------------------------
  // gate
  // ---------------------------------------------------------------------------------------------
  var gateState = 'none';
  var gateFinished = false;

  function buildControls(isTouch) {
    if (isTouch) {
      return [
        '<aside class="ss-controls" aria-label="Touch controls">',
        '  <div class="ss-controls-head">Touch Controls</div>',
        '  <ul class="ss-rows">',
        '    <li class="ss-row"><span class="ss-keys"><span class="ss-key">&#9664;</span><span class="ss-key">&#9654;</span></span><span class="ss-copy"><b>Hold</b> Steer &middot; Auto-pedal</span></li>',
        '    <li class="ss-row"><span class="ss-keys"><span class="ss-key">SKID</span></span><span class="ss-copy"><b>Hold</b> Drift &middot; score</span></li>',
        '    <li class="ss-row"><span class="ss-keys"><span class="ss-key">HOP</span></span><span class="ss-copy"><b>Tap</b> Jump &middot; clear curbs</span></li>',
        '    <li class="ss-row"><span class="ss-keys"><span class="ss-key">BRAKE</span></span><span class="ss-copy"><b>Hold</b> Brake &middot; reverse</span></li>',
        '  </ul>',
        '  <div class="ss-alt">LOOK &mdash; hold to glance back &nbsp;&middot;&nbsp; PAUSE &mdash; top centre &nbsp;&middot;&nbsp; Radio in pause</div>',
        '</aside>'
      ].join('');
    }
    return [
      '<aside class="ss-controls" aria-label="Controls">',
      '  <div class="ss-controls-head">Courier Controls <span>// Field Card</span></div>',
      '  <ul class="ss-rows">',
      '    <li class="ss-row" style="--i:0"><span class="ss-keys"><span class="ss-key">W</span><span class="ss-key">S</span></span><span class="ss-copy"><b>Pedal</b> / Brake &middot; Reverse</span></li>',
      '    <li class="ss-row" style="--i:1"><span class="ss-keys"><span class="ss-key">A</span><span class="ss-key">D</span></span><span class="ss-copy"><b>Steer</b> &middot; Lean into turns</span></li>',
      '    <li class="ss-row" style="--i:2"><span class="ss-keys"><span class="ss-key">SPACE</span></span><span class="ss-copy"><b>Hold</b> Skid &middot; <b>&times;2</b> Hop</span></li>',
      '    <li class="ss-row" style="--i:3"><span class="ss-keys"><span class="ss-key">ENTER</span></span><span class="ss-copy"><b>Pause</b> &middot; Hold the ride</span></li>',
      '    <li class="ss-row" style="--i:4"><span class="ss-keys"><span class="ss-key">R</span></span><span class="ss-copy"><b>Reset</b> &middot; Back to spawn</span></li>',
      '    <li class="ss-row" style="--i:5"><span class="ss-keys"><span class="ss-key">M</span></span><span class="ss-copy"><b>Radio</b> &middot; Change track</span></li>',
      '  </ul>',
      '  <div class="ss-alt">Shift / X / MMB &mdash; Skid &nbsp;&middot;&nbsp; Q &mdash; Look back &nbsp;&middot;&nbsp; T &mdash; Telemetry</div>',
      '</aside>'
    ].join('');
  }

  function build(container) {
    installStyle();
    container.innerHTML = '';
    var old = document.querySelector('.ss-gate');
    if (old && old.parentNode) old.parentNode.removeChild(old);

    gateState = 'loading';
    gateFinished = false;
    hasSigned = false;
    signedAt = 0;
    pendingPauses = 0;

    var readyHintHtml = IS_TOUCH
      ? '<div class="ss-stage ss-ready-hint" id="ss-ready-hint" role="button" aria-label="Tap to start"><span class="ss-return">TAP TO START</span></div>'
      : '<div class="ss-stage ss-ready-hint" id="ss-ready-hint" role="button" aria-label="Press Space to start">' +
        '<span class="ss-label">Press</span><span class="ss-return">SPACE</span><span class="ss-label">to start</span></div>';

    var root = document.createElement('div');
    root.className = 'ss-gate ss-loading' + (IS_TOUCH ? ' ss-touch' : '');
    root.id = 'ss-gate';
    root.tabIndex = -1;
    root.setAttribute('role', 'dialog');
    root.setAttribute('aria-modal', 'true');
    root.setAttribute('aria-label', 'Signature Required - start screen');
    root.innerHTML = [
      '<div class="ss-backdrop"></div><div class="ss-grid"></div>',
      '<div class="ss-corner"><b>DBLAB // Courier Dispatch</b>Fixed-gear city run<br>WebGPU Build</div>',
      buildControls(IS_TOUCH),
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
      '  ' + readyHintHtml,
      '  <div class="ss-stage ss-signed-mark" aria-live="polite">',
      '    <span class="ss-signed-word">Signed</span><span class="ss-signed-sub">Dispatch confirmed &mdash; ride safe</span>',
      '  </div>',
      '</footer>',
      '<button type="button" class="ss-tilt" id="ss-tilt" disabled aria-label="Toggle tilt steering">Tilt steering <b>OFF</b></button>',
      '<div class="ss-hint">' + (IS_TOUCH ? 'Tap to sign for the run' : 'Space signs for the run') + '</div>',
      '<div class="ss-credit"><b>Music</b> &ldquo;The Chase&rdquo; &mdash; Hotham &middot; &ldquo;runner2088.mp3&rdquo; &mdash; wekont &middot; &ldquo;Happy Trails&rdquo; &mdash; Purrple Cat<br>&ldquo;Tropical Dream&rdquo; &amp; &ldquo;Sunny Holidays&rdquo; &mdash; Surf House Productions &middot; CC BY 4.0</div>'
    ].join('');
    document.body.appendChild(root);

    window.__srGateShell = true;
    window.__srGateReady = false;
    window.__srGateStart = false;

    var fill = root.querySelector('#ss-bar-fill');
    var pct = root.querySelector('#ss-load-pct');
    var timer = setInterval(function () {
      if (gateState === 'none' || gateState === 'done') { clearInterval(timer); return; }
      var bar = document.getElementById('bar');
      var w = bar ? parseFloat(bar.style.width) : NaN;
      if (!isNaN(w) && fill && pct) {
        var clamped = Math.max(3, Math.min(100, w));
        fill.style.width = clamped + '%';
        pct.textContent = Math.round(clamped) + '%';
      }
    }, 120);

    var gameplayKeys = ['KeyW', 'KeyA', 'KeyS', 'KeyD', 'KeyQ', 'KeyC', 'KeyR', 'KeyT', 'KeyX', 'KeyM', 'Space', 'Enter', 'NumpadEnter',
      'ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight', 'ShiftLeft', 'ShiftRight'];
    var isStartKey = function (e) {
      return e.code === 'Space' || e.key === ' ' || e.key === 'Spacebar' || e.code === 'Enter' || e.code === 'NumpadEnter';
    };
    function onKey(e) {
      if (gateState === 'done') return;
      if (gateState === 'ready') {
        if (isStartKey(e)) {
          e.preventDefault();
          e.stopImmediatePropagation();
          if (!e.repeat) sign();
          return;
        }
        if (gameplayKeys.indexOf(e.code) >= 0) { e.preventDefault(); e.stopImmediatePropagation(); }
        return;
      }
      // Loading and the SIGNED stamp: swallow gameplay keys so nothing leaks into the game early.
      if (isStartKey(e) || gameplayKeys.indexOf(e.code) >= 0) { e.preventDefault(); e.stopImmediatePropagation(); }
    }
    window.addEventListener('keydown', onKey, true);

    function unlockAudio() {
      // The gate stops keydown propagation, so resume inside the gesture here.
      try {
        var actx = window.Module && Module.ueAudioContext;
        if (actx && actx.state !== 'running' && typeof actx.resume === 'function') {
          var ap = actx.resume();
          if (ap && typeof ap.catch === 'function') ap.catch(function () {});
        }
      } catch (err) {}
    }

    function enterFullscreenBestEffort() {
      if (!IS_TOUCH || IS_IOS) return;
      try {
        var el = document.documentElement;
        if (el && typeof el.requestFullscreen === 'function') {
          var fp = el.requestFullscreen({ navigationUI: 'hide' });
          if (fp && typeof fp.catch === 'function') fp.catch(function () {});
        }
      } catch (err) {}
      try {
        if (screen && screen.orientation && typeof screen.orientation.lock === 'function') {
          var op = screen.orientation.lock('landscape');
          if (op && typeof op.catch === 'function') op.catch(function () {});
        }
      } catch (err) {}
    }

    function playSignedSequence() {
      if (gateState !== 'signed-wait') return;
      gateState = 'signed';
      window.__srGateStart = true;
      hasSigned = true;
      signedAt = Date.now();
      beginPlayClock(IS_TOUCH ? 'touch' : 'keyboard');
      unlockAudio();
      root.classList.remove('ss-ready');
      root.classList.add('ss-signed');
      updateTiltButton();
      if (!IS_TOUCH) {
        try {
          if (window.Module && Module.ueWebPage && typeof Module.ueWebPage.lock === 'function') Module.ueWebPage.lock();
        } catch (err) {}
      } else {
        acquireWake();
      }
      pushState();
      setTimeout(function () { if (gateState === 'signed') { gateState = 'leaving'; root.classList.add('ss-leaving'); } }, 900);
      setTimeout(function () {
        gateState = 'done';
        window.removeEventListener('keydown', onKey, true);
        window.__srGateActive = false;
        root.classList.add('ss-gone');
        root.style.pointerEvents = 'none';
        setTimeout(function () { if (root.parentNode) root.parentNode.removeChild(root); }, 650);
      }, 1500);
    }

    function sign() {
      if (gateState !== 'ready' || gateFinished) return;
      if (lastPortrait) return; // rotate overlay is covering the gate
      gateFinished = true;
      gateState = 'signed-wait';
      // Unlock audio + request fullscreen synchronously in the tap, before any motion permission prompt.
      unlockAudio();
      enterFullscreenBestEffort();
      if (IS_TOUCH && tiltPref && tiltSupported && !tiltListening && !tiltDenied) {
        // iOS: requestPermission is invoked right here in the tap; start the run when the prompt resolves.
        enableTiltFromGesture().then(function () { playSignedSequence(); }, function () { playSignedSequence(); });
      } else {
        playSignedSequence();
      }
    }

    function onRootClick(e) {
      if (gateState !== 'ready') return;
      var t = e.target;
      if (t && t.closest && t.closest('button')) return;
      sign();
    }
    root.addEventListener('click', onRootClick);

    var readyHint = root.querySelector('#ss-ready-hint');
    if (readyHint) {
      readyHint.addEventListener('click', function (e) { e.stopPropagation(); sign(); });
    }

    var tiltBtn = root.querySelector('#ss-tilt');
    if (tiltBtn) {
      tiltBtn.addEventListener('click', function (e) {
        e.preventDefault();
        e.stopPropagation();
        if (gateState !== 'ready' || gateFinished) return;
        if (tiltListening || tiltStatus === TILT.WAITING) {
          stopTiltListening(TILT.OFF, true);
          return;
        }
        enableTiltFromGesture().then(function () {
          updateTiltButton();
          pushState();
        });
        updateTiltButton();
      });
    }
    updateTiltButton();

    root.__setReady = function () {
      if (gateState !== 'loading') return;
      gateState = 'ready';
      window.__srGateReady = true;
      if (!readyTracked) {
        readyTracked = true;
        var loadSeconds = 0;
        try { loadSeconds = Math.round((window.performance && performance.now ? performance.now() : 0) / 100) / 10; } catch (e) {}
        trackEvent('game_ready', { load_seconds: loadSeconds });
      }
      clearInterval(timer);
      if (fill) fill.style.width = '100%';
      if (pct) pct.textContent = '100%';
      root.classList.remove('ss-loading');
      root.classList.add('ss-ready');
      if (readyHint && readyHint.focus) { try { readyHint.focus(); } catch (e) {} }
      if (tiltBtn) tiltBtn.disabled = false;
      updateTiltButton();
      // Android (no permission API): restore a saved tilt preference without needing another tap.
      if (IS_TOUCH && tiltPref && tiltSupported && !tiltListening && !TILT_PERM && !tiltDenied) {
        enableTiltFromGesture();
      }
    };
    window.__srGateActive = true;

    refreshPortrait();
    requestAnimationFrame(function () {
      root.classList.add('ss-live');
      try { root.focus({ preventScroll: true }); } catch (e) {}
    });
  }

  if (window.ue && window.ue.shell) {
    window.ue.shell.register({
      hideLoader: true,
      show: function (container) { build(container); },
      handoff: function () {
        var root = document.querySelector('.ss-gate');
        if (root && root.__setReady) root.__setReady();
        // Resolve quickly so the engine cover lifts underneath our still-opaque gate; the gate stays until start.
        return new Promise(function (resolve) { setTimeout(resolve, 140); });
      }
    });
  }

  // ---------------------------------------------------------------------------------------------
  // top-level mobile wiring
  // ---------------------------------------------------------------------------------------------
  installStyle();
  installRotateOverlay();
  refreshPortrait();

  function flushBridge() {
    pushState();
    if (tiltStatus === TILT.ACTIVE) pushTilt();
  }
  setInterval(flushBridge, 250);

  window.addEventListener('resize', function () { refreshPortrait(); pushState(); });
  window.addEventListener('orientationchange', function () {
    setTimeout(function () { refreshPortrait(); pushState(); }, 60);
  });
  if (window.visualViewport && window.visualViewport.addEventListener) {
    window.visualViewport.addEventListener('resize', function () { pushState(); });
  }
  if (window.screen && screen.orientation && screen.orientation.addEventListener) {
    screen.orientation.addEventListener('change', function () {
      refreshPortrait();
      pushState();
      if (tiltListening) pushTilt();
    });
  }
  document.addEventListener('visibilitychange', function () {
    if (document.hidden) {
      pausePlayClock('hidden');
      requestPause();
      // Wake lock is dropped by the browser when hidden; clear our stale sentinel.
      wakeSentinel = null;
    } else {
      resumePlayClock();
      pushState();
      if (tiltListening && tiltStatus === TILT.ACTIVE) pushTilt();
      wakeSentinel = null;
      if (!ridePaused) acquireWake();
    }
    updateTiltButton();
  });
  window.addEventListener('pagehide', function () {
    endPlayClock('pagehide');
    if (document.hidden || IS_TOUCH) requestPause();
  });
  window.addEventListener('beforeunload', function () { endPlayClock('unload'); });
  window.addEventListener('blur', function () {
    if (IS_TOUCH && hasSigned) requestPause();
  });
  window.addEventListener('focus', function () { pushState(); });
})();
