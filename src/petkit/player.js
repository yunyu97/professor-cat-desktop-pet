// Runs inside the player window on every page and frame. It finds whatever is playing (video or
// audio, on any site), keeps it in step with the pet's play/pause/volume, and reports the title.
(function () {
  if (window.__petSet || location.hostname === 'petplayer.example') return;
  var isTop = window === window.top;
  var st = {want: true, vol: 60, muted: false}, seen = [], handlers = {}, noMedia = 0, tries = 0, clock = 0, frames = {};
  var hold = false, orders = isTop;     // an embedded frame does nothing until the page around it passes on the pet's orders
  var post = function (s) {
    try { if (window.chrome && chrome.webview) chrome.webview.postMessage(s);
          else window.webkit.messageHandlers.pet.postMessage(s); } catch (e) {}
  };
  var tell = function (o) { o.__pet = 1; if (isTop) heard(o, 'self'); else try { window.top.postMessage(o, '*'); } catch (e) {} };
  var petAt = 0;       // the pet's own orders count as "user activity" in some browsers for five seconds
  var human = function () { return navigator.userActivation && navigator.userActivation.isActive && Date.now() - petAt > 5500; };

  function add(m) {
    if (seen.indexOf(m) >= 0) return;
    seen.push(m);
    // what a person does in the player window wins over what the pet asked for
    m.addEventListener('pause', function () { if (human() && !m.ended && st.want) { st.want = false; tell({user: 'want', v: 0}); } });
    m.addEventListener('play', function () { if (human() && !st.want) { st.want = true; tell({user: 'want', v: 1}); } });
    m.addEventListener('volumechange', function () {
      var v = Math.round(m.volume * 100);
      if (human() && v !== st.vol && !m.muted) { st.vol = v; tell({user: 'vol', v: v}); }
    });
    m.addEventListener('ended', function () {      // nothing follows: play it again
      setTimeout(function () { if (m.ended && st.want && !playing()) { m.currentTime = 0; m.play().catch(function () {}); } }, 5000);
    });
  }
  var realPlay = HTMLMediaElement.prototype.play;  // also catches players that never enter the page
  HTMLMediaElement.prototype.play = function () { add(this); return realPlay.apply(this, arguments); };
  if (navigator.mediaSession) {                    // the site's own next / previous
    var realSet = navigator.mediaSession.setActionHandler.bind(navigator.mediaSession);
    navigator.mediaSession.setActionHandler = function (a, f) { handlers[a] = f; try { realSet(a, f); } catch (e) {} };
  }
  function scan() { document.querySelectorAll('video,audio').forEach(add); }
  function playing() { return seen.some(function (m) { return !m.paused && !m.ended; }); }
  function pick() {
    var best = null, top = -1;
    seen.forEach(function (m) {
      if (!m.currentSrc && !m.srcObject) return;
      var s = (!m.paused && !m.ended ? 4 : 0) + (m.duration > 30 ? 3 : 0) + (m.readyState > 1 ? 1 : 0) + (m.isConnected ? 1 : 0);
      if (s >= top) { top = s; best = m; }
    });
    return best;
  }
  function click(list) {
    for (var i = 0; i < list.length; i++) {
      var e = document.querySelector(list[i]);
      if (e) { e.click(); return true; }
    }
    return false;
  }
  var PLAY = ['.bpx-player-ctrl-play', '.sc-button-play:not(.sc-button-pause)', '.playButton', '.playControl:not(.playing)', '[data-testid=play-button]', 'a[data-res-action=play]',
              '.vp-big-play-button', '.ytp-large-play-button', '[aria-label=Play]', '[aria-label="播放"]', '.play-btn', '.btn-play'];
  var NEXT = ['.bpx-player-ctrl-next', '.next-play .video-page-card-small .title', '.rec-list .video-page-card-small .title', '.playControls__next', '[data-testid=control-button-skip-forward]', '.nxt', '[aria-label^=Next]'];
  var PREV = ['.bpx-player-ctrl-prev', '.playControls__prev', '[data-testid=control-button-skip-back]', '.prv', '[aria-label^=Previous]'];

  function title() {
    var d = navigator.mediaSession && navigator.mediaSession.metadata;
    if (d && d.title) return d.title + (d.artist ? ' - ' + d.artist : '');
    return document.title.replace(/[_\-|–]\s*(哔哩哔哩|bilibili).*$/i, '');
  }
  function tick() {
    scan();
    var m = pick();
    // when the page itself has the music, videos in its frames (often adverts) are not started
    if (isTop) forward({__petOrder: 1, hold: !!m, set: st});
    if (m) {
      noMedia = 0;
      if (orders && !human()) {
        if (Math.abs(m.volume * 100 - st.vol) > 1) m.volume = st.vol / 100;
        if (m.muted !== st.muted) m.muted = st.muted;
      }
      if (orders && !hold && st.want && m.paused && !m.ended) m.play().catch(function () {});
      if (orders && !st.want) seen.forEach(function (x) { if (!x.paused) x.pause(); });
    } else if (orders && !hold && st.want && ++noMedia % 10 === 4 && noMedia < 60) {
      // nothing yet: press the page's biggest play button (later another, in case that did nothing);
      // not sooner, because the same button would pause what is still loading
      var all = [].slice.call(document.querySelectorAll(PLAY.join(','))).filter(function (e) { return e.offsetWidth && !e.disabled; });
      all.sort(function (a, b) { return b.offsetWidth * b.offsetHeight - a.offsetWidth * a.offsetHeight; });
      if (all.length) all[(tries++ >> 1) % Math.min(2, all.length)].click();
    }
    // really running: not just asked to play, but with data to play or a clock that moves
    var running = !!m && !m.paused && !m.ended && (m.readyState > 2 || m.currentTime !== clock);
    clock = m ? m.currentTime : 0;
    if (m || isTop) tell({s: m ? 1 : 0, playing: running, t: m ? m.currentTime : 0, title: title()});
  }
  function skip(dir) {
    var h = handlers[dir > 0 ? 'nexttrack' : 'previoustrack'], m = pick();
    if (dir < 0 && m && m.currentTime > 4) { m.currentTime = 0; return; }
    if (h) { try { h({action: dir > 0 ? 'nexttrack' : 'previoustrack'}); return; } catch (e) {} }
    if (click(dir > 0 ? NEXT : PREV)) return;
    if (m && isFinite(m.duration)) m.currentTime = dir > 0 ? Math.max(0, m.duration - 0.3) : 0;
  }
  function forward(o) { for (var i = 0; i < window.frames.length; i++) try { window.frames[i].postMessage(o, '*'); } catch (e) {} }
  function order(o) {
    if (o.set) { st = {want: o.set.want, vol: o.set.vol, muted: o.set.muted}; orders = true; hold = !!o.hold; }
    if (o.skip || o.fresh) petAt = Date.now();
    if (o.skip) { if (pick() || handlers.nexttrack) skip(o.skip); }
    if (o.fresh || !o.set || !isTop) forward(o);
    if (o.set && isTop) tick();
  }
  // reports from this page and its frames; the one that is playing is passed on once a second
  function heard(o, from) {
    if (o.user) { st[o.user] = o.user === 'want' ? !!o.v : o.v; post(['U', o.user, o.v].join('\t')); return; }
    o.at = Date.now();
    frames[from] = o;
    if (from !== 'self') return;
    var best = o;
    Object.keys(frames).forEach(function (k) {
      var f = frames[k];
      if (o.at - f.at < 2500 && (f.s + (f.playing ? 2 : 0) > best.s + (best.playing ? 2 : 0))) best = f;
    });
    var name = (best !== o && o.title) || best.title || '';
    post(['S', best.s, best.playing ? 1 : 2, st.vol, st.muted ? 1 : 0, 0, 0, st.want ? 1 : 0,
          best.t.toFixed(1), String(name).replace(/[\t\r\n]+/g, ' '), ''].join('\t'));
  }
  var ids = 0, sources = [];
  window.addEventListener('message', function (e) {
    var o = e.data;
    if (!o || typeof o !== 'object') return;
    if (o.__petOrder && e.source === window.parent) order(o);
    else if (o.__pet && isTop) {
      var i = sources.indexOf(e.source);
      if (i < 0) { sources.push(e.source); i = sources.length - 1; }
      heard(o, 'f' + i);
    }
  });
  window.__petSet = function (want, vol, muted) { petAt = Date.now(); order({__petOrder: 1, fresh: 1, set: {want: want, vol: vol, muted: muted}}); };
  window.__petSkip = function (d) { petAt = Date.now(); order({__petOrder: 1, skip: d}); };
  setInterval(tick, 1000);
})();
