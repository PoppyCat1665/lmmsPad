(function () {
  'use strict';

  var NOTE_NAMES = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];
  var BLACK_PCS = { 1: true, 3: true, 6: true, 8: true, 10: true };

  var SCALES = {
    off:          { label: 'Off',          pcs: null },
    c_major:      { label: 'C Major',      pcs: [0, 2, 4, 5, 7, 9, 11] },
    a_minor:      { label: 'A Minor',      pcs: [9, 11, 0, 2, 4, 5, 7] },
    c_pent:       { label: 'C Pentatonic', pcs: [0, 2, 4, 7, 9] },
    a_minor_pent: { label: 'A Minor Pent', pcs: [9, 0, 2, 4, 7] },
    d_dorian:     { label: 'D Dorian',     pcs: [2, 4, 5, 7, 9, 11, 0] },
    f_major:      { label: 'F Major',      pcs: [5, 7, 9, 10, 0, 2, 4] },
    g_major:      { label: 'G Major',      pcs: [7, 9, 11, 0, 2, 4, 6] },
    g_minor:      { label: 'G Minor',      pcs: [7, 9, 10, 0, 2, 3, 5] },
    e_minor:      { label: 'E Minor',      pcs: [4, 6, 7, 9, 11, 0, 2] },
    a_blues:      { label: 'A Blues',      pcs: [9, 0, 2, 3, 4, 7] }
  };

  var STORAGE_CLIENT_ID = 'lmms_gdrive_client_id';
  var STORAGE_CURRENT_FILE = 'lmms_gdrive_current_file';
  var GDRIVE_SCOPE = 'https://www.googleapis.com/auth/drive.file';
  var GDRIVE_UPLOAD_URL = 'https://www.googleapis.com/upload/drive/v3/files';
  var GDRIVE_FILES_URL = 'https://www.googleapis.com/drive/v3/files';

  var PIANO_DOCK_HEIGHT_PX = 222;
  var NUM_KEYS_CHROMATIC = 25; // 2 octaves + top C

  var state = {
    module: null,
    pianoOpen: false,
    baseOctave: 3, // C3..C5
    scaleId: 'off',
    scaleMode: 'highlight', // 'highlight' | 'filter'
    playing: false,
    recording: false,
    recSnapArmed: false,
    snapDiv: 16,
    metronome: false,
    countIn: false,
    countInBeat: 0,
    tempo: 140,
    instrumentName: 'TripleOscillator',
    projectName: ''
  };

  // Tempo popover state
  var tempoOpen = false;
  var tempoInitialBpm = 140;
  var tempoEntryDigits = '';
  var tapTimes = [];

  // Multi-touch tracking
  var activePointers = new Map(); // pointerId -> { midi, el }
  var noteRefCounts = new Map();  // midi -> count
  var keyRectCache = [];          // [{ midi, el, isBlack, rect }]
  var cacheDirty = true;

  // Google Drive OAuth2 state
  var gisLoadingPromise = null;
  var tokenClient = null;
  var accessToken = null;
  var tokenExpiresAt = 0;
  var cachedDriveFiles = [];
  var selectedSaveExt = 'mmpz';
  var modalMode = null; // 'config' | 'save' | 'open'
  var pendingAfterConfig = null;
  var toastTimer = null;

  // DOM refs
  var dockEl = document.getElementById('touch-piano-dock');
  var collapsedPillEl = document.getElementById('piano-collapsed-pill');
  var keysContainerEl = document.getElementById('piano-keys');
  var instrLabelEl = document.getElementById('tp-instrument-name');
  var octDownBtn = document.getElementById('tp-oct-down');
  var octUpBtn = document.getElementById('tp-oct-up');
  var octLabelEl = document.getElementById('tp-octave-label');
  var scaleSelectEl = document.getElementById('tp-scale-select');
  var scaleModeBtn = document.getElementById('tp-scale-mode');
  var recSnapBtn = document.getElementById('tp-recsnap-btn');
  var snapSelectEl = document.getElementById('tp-snap-select');
  var metroBtn = document.getElementById('tp-metro-btn');
  var countInBtn = document.getElementById('tp-countin-btn');
  var countInBadgeEl = document.getElementById('tp-countin-badge');
  var collapseBtn = document.getElementById('tp-collapse-btn');
  var toastEl = document.getElementById('studio-toast');

  // Drive modal refs
  var gdModalEl = document.getElementById('gdrive-modal');
  var gdTitleEl = document.getElementById('gd-modal-title');
  var gdCloseBtn = document.getElementById('gd-close-btn');
  var gdCancelBtn = document.getElementById('gd-cancel-btn');
  var gdActionBtn = document.getElementById('gd-action-btn');
  var gdViewConfig = document.getElementById('gd-view-config');
  var gdViewSave = document.getElementById('gd-view-save');
  var gdViewOpen = document.getElementById('gd-view-open');
  var gdOriginEl = document.getElementById('gd-origin-display');
  var gdClientIdInput = document.getElementById('gd-client-id-input');
  var gdSaveNameInput = document.getElementById('gd-save-name-input');
  var gdExtMmpzBtn = document.getElementById('gd-ext-mmpz');
  var gdExtMmpBtn = document.getElementById('gd-ext-mmp');
  var gdSearchInput = document.getElementById('gd-search-input');
  var gdRefreshBtn = document.getElementById('gd-refresh-btn');
  var gdFileListEl = document.getElementById('gd-file-list');
  var gdSaveNewBtn = document.getElementById('gd-save-new-btn');
  var gdConfigBtn = document.getElementById('gd-config-btn');

  // Tempo popover refs
  var tempoPopoverEl = document.getElementById('tempo-popover');
  var tempoReadoutEl = document.getElementById('tempo-readout');
  var tempoEntryHintEl = document.getElementById('tempo-entry-hint');
  var tempoSliderEl = document.getElementById('tempo-slider');
  var tempoTapBtn = document.getElementById('tempo-tap-btn');
  var tempoCloseBtn = document.getElementById('tempo-close-btn');
  var tempoCancelBtn = document.getElementById('tempo-cancel-btn');
  var tempoDoneBtn = document.getElementById('tempo-done-btn');

  function showToast(msg, kind, durationMs) {
    if (!toastEl) return;
    toastEl.textContent = msg;
    toastEl.className = 'visible' + (kind ? ' ' + kind : '');
    if (toastTimer) clearTimeout(toastTimer);
    toastTimer = setTimeout(function () {
      toastEl.classList.remove('visible');
    }, durationMs || 2600);
  }

  function callWasm(name, returnType, argTypes, args) {
    var mod = state.module || window.lmmsModule;
    if (!mod) return null;
    try {
      if (typeof mod.ccall === 'function') {
        return mod.ccall(name, returnType, argTypes || [], args || []);
      }
      var fn = mod['_' + name];
      if (typeof fn === 'function') {
        return fn.apply(null, args || []);
      }
    } catch (err) {
      console.warn('[LMMS Studio] callWasm failed:', name, err);
    }
    return null;
  }

  function noteName(midi) {
    var octave = Math.floor(midi / 12) - 1;
    return NOTE_NAMES[midi % 12] + octave;
  }

  function isInScale(midi) {
    var scale = SCALES[state.scaleId];
    if (!scale || !scale.pcs) return true;
    return scale.pcs.indexOf(midi % 12) !== -1;
  }

  function updateOctaveLabel() {
    var low = (state.baseOctave + 1) * 12;
    var high = low + 24;
    if (octLabelEl) {
      octLabelEl.textContent = noteName(low) + '–' + noteName(high);
    }
  }

  function rebuildKeyRectCache() {
    keyRectCache = [];
    if (!keysContainerEl) return;
    var keyEls = keysContainerEl.querySelectorAll('.piano-key');
    var blacks = [];
    var whites = [];
    keyEls.forEach(function (el) {
      var entry = {
        midi: parseInt(el.dataset.midi, 10),
        el: el,
        isBlack: el.classList.contains('black'),
        rect: el.getBoundingClientRect()
      };
      if (entry.isBlack) blacks.push(entry);
      else whites.push(entry);
    });
    // Check black keys first so overlapping black keys always win hit-testing.
    keyRectCache = blacks.concat(whites);
    cacheDirty = false;
  }

  function renderKeyboard() {
    if (!keysContainerEl) return;
    releaseAllNotes();
    keysContainerEl.innerHTML = '';

    var baseMidi = (state.baseOctave + 1) * 12; // baseOctave 3 => MIDI 48 (C3)
    var scaleActive = state.scaleId !== 'off';
    var filterMode = scaleActive && state.scaleMode === 'filter';

    var whiteRow = document.createElement('div');
    whiteRow.className = 'piano-white-row';

    if (filterMode) {
      // Render only in-scale keys evenly across the full dock width.
      for (var offset = 0; offset < NUM_KEYS_CHROMATIC; offset++) {
        var midi = baseMidi + offset;
        if (!isInScale(midi)) continue;
        var keyEl = document.createElement('div');
        keyEl.className = 'piano-key white in-scale';
        keyEl.dataset.midi = String(midi);
        var fill = document.createElement('div');
        fill.className = 'vel-fill';
        var label = document.createElement('span');
        label.className = 'key-label';
        label.textContent = noteName(midi);
        keyEl.appendChild(fill);
        keyEl.appendChild(label);
        whiteRow.appendChild(keyEl);
      }
      keysContainerEl.appendChild(whiteRow);
    } else {
      var whiteMidis = [];
      for (var i = 0; i < NUM_KEYS_CHROMATIC; i++) {
        var m = baseMidi + i;
        if (!BLACK_PCS[m % 12]) {
          whiteMidis.push(m);
        }
      }
      var whiteCount = whiteMidis.length;
      var whiteWidthPct = 100 / whiteCount;

      whiteMidis.forEach(function (wm) {
        var inSc = isInScale(wm);
        var wEl = document.createElement('div');
        wEl.className = 'piano-key white';
        if (scaleActive) {
          wEl.classList.add(inSc ? 'in-scale' : 'out-of-scale');
        }
        wEl.dataset.midi = String(wm);

        var fill = document.createElement('div');
        fill.className = 'vel-fill';
        wEl.appendChild(fill);

        if (wm % 12 === 0 || (scaleActive && inSc)) {
          var lbl = document.createElement('span');
          lbl.className = 'key-label';
          lbl.textContent = wm % 12 === 0 ? noteName(wm) : NOTE_NAMES[wm % 12];
          wEl.appendChild(lbl);
        }
        whiteRow.appendChild(wEl);
      });
      keysContainerEl.appendChild(whiteRow);

      // Position black keys relative to preceding white key boundary.
      var whiteIndex = -1;
      for (var j = 0; j < NUM_KEYS_CHROMATIC; j++) {
        var bm = baseMidi + j;
        if (!BLACK_PCS[bm % 12]) {
          whiteIndex++;
        } else if (whiteIndex >= 0 && whiteIndex < whiteCount - 1) {
          var bInSc = isInScale(bm);
          var bEl = document.createElement('div');
          bEl.className = 'piano-key black';
          if (scaleActive) {
            bEl.classList.add(bInSc ? 'in-scale' : 'out-of-scale');
          }
          bEl.dataset.midi = String(bm);
          var bw = whiteWidthPct * 0.62;
          bEl.style.width = bw + '%';
          bEl.style.left = ((whiteIndex + 1) * whiteWidthPct - bw / 2) + '%';

          var bFill = document.createElement('div');
          bFill.className = 'vel-fill';
          bEl.appendChild(bFill);

          if (scaleActive && bInSc) {
            var bLbl = document.createElement('span');
            bLbl.className = 'key-label';
            bLbl.textContent = NOTE_NAMES[bm % 12];
            bEl.appendChild(bLbl);
          }
          keysContainerEl.appendChild(bEl);
        }
      }
    }

    updateOctaveLabel();
    cacheDirty = true;
    requestAnimationFrame(rebuildKeyRectCache);
  }

  function findKeyAt(clientX, clientY) {
    if (cacheDirty || keyRectCache.length === 0) {
      rebuildKeyRectCache();
    }
    for (var i = 0; i < keyRectCache.length; i++) {
      var entry = keyRectCache[i];
      var r = entry.rect;
      if (clientX >= r.left && clientX <= r.right && clientY >= r.top && clientY <= r.bottom) {
        return entry;
      }
    }
    return null;
  }

  function computeVelocity(clientY, rect) {
    var relY = rect.height > 0 ? (clientY - rect.top) / rect.height : 0.7;
    if (relY < 0) relY = 0;
    if (relY > 1) relY = 1;
    // Higher tap = softer (32), lower tap = louder (127).
    return Math.round(32 + relY * 95);
  }

  function triggerNoteOn(midi, velocity, el) {
    var prevCount = noteRefCounts.get(midi) || 0;
    noteRefCounts.set(midi, prevCount + 1);
    if (el) {
      el.classList.add('pressed');
      el.style.setProperty('--vel-pct', Math.round((velocity / 127) * 100) + '%');
    }
    if (prevCount === 0) {
      callWasm('lmms_wasm_note_on', null, ['number', 'number'], [midi, velocity]);
    }
  }

  function triggerNoteOff(midi, el) {
    var prevCount = noteRefCounts.get(midi) || 0;
    var nextCount = Math.max(0, prevCount - 1);
    if (nextCount === 0) {
      noteRefCounts.delete(midi);
      if (el) {
        el.classList.remove('pressed');
        el.style.removeProperty('--vel-pct');
      }
      callWasm('lmms_wasm_note_off', null, ['number'], [midi]);
    } else {
      noteRefCounts.set(midi, nextCount);
    }
  }

  function releaseAllNotes() {
    activePointers.forEach(function (info) {
      if (info.el) {
        info.el.classList.remove('pressed');
        info.el.style.removeProperty('--vel-pct');
      }
    });
    activePointers.clear();
    noteRefCounts.clear();
    callWasm('lmms_wasm_all_notes_off', null, [], []);
  }

  function bindPianoPointerEvents() {
    if (!keysContainerEl) return;

    keysContainerEl.addEventListener('pointerdown', function (e) {
      e.preventDefault();
      try { keysContainerEl.setPointerCapture(e.pointerId); } catch (_) {}
      var hit = findKeyAt(e.clientX, e.clientY);
      if (!hit) return;
      var vel = computeVelocity(e.clientY, hit.rect);
      activePointers.set(e.pointerId, { midi: hit.midi, el: hit.el });
      triggerNoteOn(hit.midi, vel, hit.el);
    }, { passive: false });

    keysContainerEl.addEventListener('pointermove', function (e) {
      if (!activePointers.has(e.pointerId)) return;
      e.preventDefault();
      var current = activePointers.get(e.pointerId);
      var hit = findKeyAt(e.clientX, e.clientY);
      if (!hit) {
        triggerNoteOff(current.midi, current.el);
        activePointers.delete(e.pointerId);
        return;
      }
      if (hit.midi !== current.midi) {
        triggerNoteOff(current.midi, current.el);
        var vel = computeVelocity(e.clientY, hit.rect);
        activePointers.set(e.pointerId, { midi: hit.midi, el: hit.el });
        triggerNoteOn(hit.midi, vel, hit.el);
      } else {
        var updVel = computeVelocity(e.clientY, hit.rect);
        hit.el.style.setProperty('--vel-pct', Math.round((updVel / 127) * 100) + '%');
      }
    }, { passive: false });

    function onPointerEnd(e) {
      if (!activePointers.has(e.pointerId)) return;
      var current = activePointers.get(e.pointerId);
      activePointers.delete(e.pointerId);
      triggerNoteOff(current.midi, current.el);
    }

    keysContainerEl.addEventListener('pointerup', onPointerEnd);
    keysContainerEl.addEventListener('pointercancel', onPointerEnd);
    keysContainerEl.addEventListener('lostpointercapture', onPointerEnd);

    window.addEventListener('blur', releaseAllNotes);
    document.addEventListener('visibilitychange', function () {
      if (document.hidden) releaseAllNotes();
    });
    window.addEventListener('resize', function () {
      cacheDirty = true;
    });
  }

  function setPianoOpen(open) {
    state.pianoOpen = !!open;
    if (dockEl) dockEl.classList.toggle('open', state.pianoOpen);
    if (collapsedPillEl) collapsedPillEl.classList.toggle('hidden', state.pianoOpen);

    var safeBottom = 0;
    if (state.pianoOpen) {
      document.documentElement.style.setProperty('--piano-height', 'calc(' + PIANO_DOCK_HEIGHT_PX + 'px + var(--safe-bottom, 0px))');
    } else {
      document.documentElement.style.setProperty('--piano-height', '0px');
      releaseAllNotes();
    }
    void safeBottom;

    cacheDirty = true;
    // Trigger Qt6 WASM container resize during and after CSS transition.
    window.dispatchEvent(new Event('resize'));
    setTimeout(function () {
      cacheDirty = true;
      window.dispatchEvent(new Event('resize'));
      if (state.pianoOpen) rebuildKeyRectCache();
    }, 220);
  }

  function syncDockControls() {
    if (instrLabelEl) {
      instrLabelEl.textContent = state.instrumentName || 'No Instrument';
    }
    if (recSnapBtn) {
      recSnapBtn.classList.toggle('rec-armed', state.recSnapArmed && !state.recording);
      recSnapBtn.classList.toggle('rec-live', state.recording);
      if (state.countInBeat > 0) {
        recSnapBtn.textContent = '● Count: ' + state.countInBeat;
      } else if (state.recording) {
        recSnapBtn.textContent = '● REC';
      } else {
        recSnapBtn.textContent = '● Rec+Snap';
      }
    }
    if (snapSelectEl && String(state.snapDiv) !== snapSelectEl.value) {
      snapSelectEl.value = String(state.snapDiv);
    }
    if (metroBtn) {
      metroBtn.classList.toggle('active', state.metronome);
    }
    if (countInBtn) {
      countInBtn.classList.toggle('active', state.countIn);
    }
    if (countInBadgeEl) {
      countInBadgeEl.classList.toggle('visible', state.countInBeat > 0);
      if (state.countInBeat > 0) {
        countInBadgeEl.textContent = String(state.countInBeat);
      }
    }
    if (scaleModeBtn) {
      scaleModeBtn.textContent = state.scaleMode === 'filter' ? 'Filter' : 'Highlight';
      scaleModeBtn.classList.toggle('active', state.scaleId !== 'off' && state.scaleMode === 'filter');
    }
  }

  // ---- Google Drive OAuth2 (GIS) + Drive REST API v3 ----

  function getConfiguredClientId() {
    var stored = '';
    try { stored = (localStorage.getItem(STORAGE_CLIENT_ID) || '').trim(); } catch (_) {}
    if (stored) return stored;

    try {
      var params = new URLSearchParams(window.location.search);
      var qp = (params.get('gdrive_client_id') || '').trim();
      if (qp) {
        localStorage.setItem(STORAGE_CLIENT_ID, qp);
        return qp;
      }
    } catch (_) {}

    var built = String(window.LMMS_GDRIVE_CLIENT_ID || '').trim();
    if (built && built !== '__LMMS_GDRIVE_CLIENT_ID__') return built;
    return '';
  }

  function getCurrentDriveFile() {
    try {
      var raw = localStorage.getItem(STORAGE_CURRENT_FILE);
      return raw ? JSON.parse(raw) : null;
    } catch (_) {
      return null;
    }
  }

  function setCurrentDriveFile(info) {
    try {
      if (info && info.id) {
        localStorage.setItem(STORAGE_CURRENT_FILE, JSON.stringify({ id: info.id, name: info.name || 'project.mmpz' }));
      } else {
        localStorage.removeItem(STORAGE_CURRENT_FILE);
      }
    } catch (_) {}
  }

  function loadGisScript() {
    if (window.google && window.google.accounts && window.google.accounts.oauth2) {
      return Promise.resolve();
    }
    if (gisLoadingPromise) return gisLoadingPromise;
    gisLoadingPromise = new Promise(function (resolve, reject) {
      var s = document.createElement('script');
      s.src = 'https://accounts.google.com/gsi/client';
      s.async = true;
      s.defer = true;
      s.onload = function () { resolve(); };
      s.onerror = function () {
        gisLoadingPromise = null;
        reject(new Error('Could not load Google Identity Services script.'));
      };
      document.head.appendChild(s);
    });
    return gisLoadingPromise;
  }

  function ensureAccessToken(clientId) {
    if (accessToken && Date.now() < tokenExpiresAt - 30000) {
      return Promise.resolve(accessToken);
    }
    return loadGisScript().then(function () {
      return new Promise(function (resolve, reject) {
        try {
          tokenClient = window.google.accounts.oauth2.initTokenClient({
            client_id: clientId,
            scope: GDRIVE_SCOPE,
            callback: function (resp) {
              if (resp && resp.access_token) {
                accessToken = resp.access_token;
                tokenExpiresAt = Date.now() + ((parseInt(resp.expires_in, 10) || 3500) * 1000);
                resolve(accessToken);
              } else {
                reject(new Error((resp && resp.error_description) || (resp && resp.error) || 'Google sign-in cancelled.'));
              }
            },
            error_callback: function (err) {
              reject(new Error((err && err.message) || 'Google sign-in popup blocked or failed.'));
            }
          });
          tokenClient.requestAccessToken({ prompt: accessToken ? '' : 'consent' });
        } catch (err) {
          reject(err);
        }
      });
    });
  }

  function buildMultipartBody(metadata, fileBytes, mimeType) {
    var boundary = '-------lmms_wasm_' + Math.random().toString(36).slice(2);
    var head =
      '--' + boundary + '\r\n' +
      'Content-Type: application/json; charset=UTF-8\r\n\r\n' +
      JSON.stringify(metadata) + '\r\n' +
      '--' + boundary + '\r\n' +
      'Content-Type: ' + mimeType + '\r\n\r\n';
    var tail = '\r\n--' + boundary + '--';
    return {
      contentType: 'multipart/related; boundary=' + boundary,
      body: new Blob([head, fileBytes, tail], { type: 'multipart/related; boundary=' + boundary })
    };
  }

  function openModal(mode) {
    modalMode = mode;
    if (!gdModalEl) return;
    gdViewConfig.classList.toggle('active', mode === 'config');
    gdViewSave.classList.toggle('active', mode === 'save');
    gdViewOpen.classList.toggle('active', mode === 'open');

    if (mode === 'config') {
      gdTitleEl.textContent = 'Google Drive Setup';
      if (gdOriginEl) gdOriginEl.textContent = window.location.origin;
      if (gdClientIdInput) gdClientIdInput.value = getConfiguredClientId();
      gdActionBtn.textContent = 'Save & Continue';
      gdActionBtn.style.display = '';
    } else if (mode === 'save') {
      gdTitleEl.textContent = 'Save to Google Drive';
      var base = (state.projectName || 'Untitled').replace(/\.(mmpz|mmp)$/i, '');
      if (gdSaveNameInput) gdSaveNameInput.value = base;
      updateSaveExtButtons();
      gdActionBtn.textContent = 'Save to Drive';
      gdActionBtn.style.display = '';
    } else if (mode === 'open') {
      gdTitleEl.textContent = 'Open from Google Drive';
      gdActionBtn.style.display = 'none';
    }

    gdModalEl.classList.add('open');
  }

  function closeModal() {
    modalMode = null;
    pendingAfterConfig = null;
    if (gdModalEl) gdModalEl.classList.remove('open');
  }

  function updateSaveExtButtons() {
    if (gdExtMmpzBtn) gdExtMmpzBtn.classList.toggle('primary', selectedSaveExt === 'mmpz');
    if (gdExtMmpBtn) gdExtMmpBtn.classList.toggle('primary', selectedSaveExt === 'mmp');
  }

  function performDriveUpload(fileName, existingFileId) {
    var clientId = getConfiguredClientId();
    if (!clientId) {
      pendingAfterConfig = function () { performDriveUpload(fileName, existingFileId); };
      openModal('config');
      return;
    }

    var mod = state.module || window.lmmsModule;
    if (!mod || !mod.FS) {
      showToast('WASM runtime not ready yet', 'error');
      return;
    }

    var ext = fileName.toLowerCase().endsWith('.mmp') ? 'mmp' : 'mmpz';
    var vfsPath = '/tmp/gdrive_sync.' + ext;
    var ok = callWasm('lmms_wasm_save_project_vfs', 'number', ['string'], [vfsPath]);
    if (!ok) {
      showToast('Failed to serialize LMMS project', 'error');
      return;
    }

    var bytes;
    try {
      bytes = mod.FS.readFile(vfsPath);
    } catch (err) {
      showToast('Could not read serialized project file', 'error');
      return;
    }

    showToast('Syncing to Drive…', 'info', 8000);

    ensureAccessToken(clientId).then(function (token) {
      var mimeType = ext === 'mmpz' ? 'application/x-lmms-project' : 'application/xml';
      var metadata = existingFileId ? { name: fileName } : { name: fileName, mimeType: mimeType };
      var mp = buildMultipartBody(metadata, bytes, mimeType);
      var url = existingFileId
        ? GDRIVE_UPLOAD_URL + '/' + encodeURIComponent(existingFileId) + '?uploadType=multipart&fields=id,name'
        : GDRIVE_UPLOAD_URL + '?uploadType=multipart&fields=id,name';
      var method = existingFileId ? 'PATCH' : 'POST';

      return fetch(url, {
        method: method,
        headers: {
          'Authorization': 'Bearer ' + token,
          'Content-Type': mp.contentType
        },
        body: mp.body
      }).then(function (resp) {
        if (resp.status === 404 && existingFileId) {
          // Existing file was deleted on Drive; fall back to creating a new file.
          setCurrentDriveFile(null);
          return performDriveUpload(fileName, null);
        }
        if (!resp.ok) {
          return resp.text().then(function (txt) {
            throw new Error('Drive upload failed (' + resp.status + '): ' + txt.slice(0, 120));
          });
        }
        return resp.json().then(function (saved) {
          setCurrentDriveFile({ id: saved.id, name: saved.name || fileName });
          state.projectName = saved.name || fileName;
          showToast('Saved to Drive ✓ (' + (saved.name || fileName) + ')', 'success', 3200);
        });
      });
    }).catch(function (err) {
      console.error('[LMMS Drive] Save error:', err);
      showToast(err && err.message ? err.message : 'Drive save failed', 'error', 4500);
    });
  }

  function renderDriveFileList(filterText) {
    if (!gdFileListEl) return;
    var q = (filterText || '').trim().toLowerCase();
    var filtered = cachedDriveFiles.filter(function (f) {
      return !q || (f.name || '').toLowerCase().indexOf(q) !== -1;
    });

    gdFileListEl.innerHTML = '';
    if (filtered.length === 0) {
      var empty = document.createElement('div');
      empty.className = 'gd-note';
      empty.textContent = cachedDriveFiles.length === 0
        ? 'No .mmp or .mmpz projects found in Drive yet.'
        : 'No matching projects.';
      gdFileListEl.appendChild(empty);
      return;
    }

    filtered.forEach(function (file) {
      var btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'gd-file-item';

      var nameEl = document.createElement('span');
      nameEl.className = 'gd-file-name';
      nameEl.textContent = file.name || 'Untitled.mmpz';

      var metaEl = document.createElement('span');
      metaEl.className = 'gd-file-meta';
      var kb = file.size ? Math.max(1, Math.round(parseInt(file.size, 10) / 1024)) + ' KB' : '';
      var dt = file.modifiedTime ? new Date(file.modifiedTime).toLocaleString() : '';
      metaEl.textContent = [kb, dt].filter(Boolean).join(' • ');

      btn.appendChild(nameEl);
      btn.appendChild(metaEl);
      btn.addEventListener('click', function () {
        downloadAndOpenDriveFile(file);
      });
      gdFileListEl.appendChild(btn);
    });
  }

  function fetchDriveFiles() {
    var clientId = getConfiguredClientId();
    if (!clientId) {
      pendingAfterConfig = function () { openFromDrive(); };
      openModal('config');
      return;
    }
    if (gdFileListEl) {
      gdFileListEl.innerHTML = '<div class="gd-note">Loading projects from Google Drive…</div>';
    }
    ensureAccessToken(clientId).then(function (token) {
      var q = "(name contains '.mmp' or name contains '.mmpz') and trashed=false";
      var url = GDRIVE_FILES_URL +
        '?q=' + encodeURIComponent(q) +
        '&fields=files(id,name,modifiedTime,size)&orderBy=modifiedTime%20desc&pageSize=50';
      return fetch(url, {
        headers: { 'Authorization': 'Bearer ' + token }
      });
    }).then(function (resp) {
      if (!resp.ok) {
        return resp.text().then(function (txt) {
          throw new Error('Drive list failed (' + resp.status + '): ' + txt.slice(0, 120));
        });
      }
      return resp.json();
    }).then(function (data) {
      cachedDriveFiles = (data && Array.isArray(data.files)) ? data.files : [];
      renderDriveFileList(gdSearchInput ? gdSearchInput.value : '');
    }).catch(function (err) {
      console.error('[LMMS Drive] List error:', err);
      if (gdFileListEl) {
        gdFileListEl.innerHTML = '<div class="gd-note" style="color:#f87171;"></div>';
        gdFileListEl.firstChild.textContent = err && err.message ? err.message : 'Failed to list Drive files.';
      }
      showToast(err && err.message ? err.message : 'Drive error', 'error', 4000);
    });
  }

  function downloadAndOpenDriveFile(file) {
    var clientId = getConfiguredClientId();
    var mod = state.module || window.lmmsModule;
    if (!mod || !mod.FS) {
      showToast('WASM runtime not ready yet', 'error');
      return;
    }

    closeModal();
    showToast('Downloading ' + file.name + '…', 'info', 8000);

    ensureAccessToken(clientId).then(function (token) {
      return fetch(GDRIVE_FILES_URL + '/' + encodeURIComponent(file.id) + '?alt=media', {
        headers: { 'Authorization': 'Bearer ' + token }
      });
    }).then(function (resp) {
      if (!resp.ok) {
        throw new Error('Download failed (' + resp.status + ')');
      }
      return resp.arrayBuffer();
    }).then(function (buf) {
      var safeName = (file.name || 'project.mmpz').replace(/[^\w.\- ]+/g, '_');
      try { mod.FS.mkdir('/tmp'); } catch (_) {}
      try { mod.FS.mkdir('/tmp/gdrive'); } catch (_) {}
      var vfsPath = '/tmp/gdrive/' + safeName;
      mod.FS.writeFile(vfsPath, new Uint8Array(buf));

      var ok = callWasm('lmms_wasm_load_project_vfs', 'number', ['string'], [vfsPath]);
      if (ok) {
        setCurrentDriveFile({ id: file.id, name: file.name || safeName });
        state.projectName = file.name || safeName;
        showToast('Loaded from Drive ✓ (' + (file.name || safeName) + ')', 'success', 3200);
      } else {
        showToast('Failed to load project into LMMS', 'error', 4000);
      }
    }).catch(function (err) {
      console.error('[LMMS Drive] Open error:', err);
      showToast(err && err.message ? err.message : 'Drive open failed', 'error', 4500);
    });
  }

  function saveToDrive(forcePrompt) {
    var clientId = getConfiguredClientId();
    if (!clientId) {
      pendingAfterConfig = function () { saveToDrive(forcePrompt); };
      openModal('config');
      return;
    }
    var current = getCurrentDriveFile();
    if (!forcePrompt && current && current.id) {
      performDriveUpload(current.name, current.id);
    } else {
      openModal('save');
    }
  }

  function openFromDrive() {
    var clientId = getConfiguredClientId();
    if (!clientId) {
      pendingAfterConfig = function () { openFromDrive(); };
      openModal('config');
      return;
    }
    openModal('open');
    fetchDriveFiles();
  }

  // ---- Wire up UI events ----
  if (collapsedPillEl) {
    collapsedPillEl.addEventListener('click', function () { setPianoOpen(true); });
  }
  if (collapseBtn) {
    collapseBtn.addEventListener('click', function () { setPianoOpen(false); });
  }
  if (octDownBtn) {
    octDownBtn.addEventListener('click', function () {
      state.baseOctave = Math.max(1, state.baseOctave - 1);
      renderKeyboard();
    });
  }
  if (octUpBtn) {
    octUpBtn.addEventListener('click', function () {
      state.baseOctave = Math.min(6, state.baseOctave + 1);
      renderKeyboard();
    });
  }
  if (scaleSelectEl) {
    scaleSelectEl.addEventListener('change', function () {
      state.scaleId = scaleSelectEl.value || 'off';
      renderKeyboard();
      syncDockControls();
    });
  }
  if (scaleModeBtn) {
    scaleModeBtn.addEventListener('click', function () {
      state.scaleMode = state.scaleMode === 'highlight' ? 'filter' : 'highlight';
      renderKeyboard();
      syncDockControls();
    });
  }
  if (recSnapBtn) {
    recSnapBtn.addEventListener('click', function () {
      var next = !state.recSnapArmed;
      state.recSnapArmed = next;
      syncDockControls();
      callWasm('lmms_wasm_set_record_snap', null, ['number'], [next ? 1 : 0]);
    });
  }
  if (snapSelectEl) {
    snapSelectEl.addEventListener('change', function () {
      var denom = parseInt(snapSelectEl.value, 10) || 16;
      state.snapDiv = denom;
      callWasm('lmms_wasm_set_snap_div', null, ['number'], [denom]);
    });
  }
  if (metroBtn) {
    metroBtn.addEventListener('click', function () {
      var next = !state.metronome;
      state.metronome = next;
      syncDockControls();
      callWasm('lmms_wasm_set_metronome', null, ['number'], [next ? 1 : 0]);
    });
  }
  if (countInBtn) {
    countInBtn.addEventListener('click', function () {
      var next = !state.countIn;
      state.countIn = next;
      syncDockControls();
      callWasm('lmms_wasm_set_count_in', null, ['number'], [next ? 1 : 0]);
    });
  }

  // Modal events
  if (gdCloseBtn) gdCloseBtn.addEventListener('click', closeModal);
  if (gdCancelBtn) gdCancelBtn.addEventListener('click', closeModal);
  if (gdModalEl) {
    gdModalEl.addEventListener('click', function (e) {
      if (e.target === gdModalEl) closeModal();
    });
  }
  if (gdExtMmpzBtn) {
    gdExtMmpzBtn.addEventListener('click', function () {
      selectedSaveExt = 'mmpz';
      updateSaveExtButtons();
    });
  }
  if (gdExtMmpBtn) {
    gdExtMmpBtn.addEventListener('click', function () {
      selectedSaveExt = 'mmp';
      updateSaveExtButtons();
    });
  }
  if (gdSearchInput) {
    gdSearchInput.addEventListener('input', function () {
      renderDriveFileList(gdSearchInput.value);
    });
  }
  if (gdRefreshBtn) {
    gdRefreshBtn.addEventListener('click', fetchDriveFiles);
  }
  if (gdSaveNewBtn) {
    gdSaveNewBtn.addEventListener('click', function () {
      saveToDrive(true);
    });
  }
  if (gdConfigBtn) {
    gdConfigBtn.addEventListener('click', function () {
      pendingAfterConfig = function () { openFromDrive(); };
      openModal('config');
    });
  }
  if (gdActionBtn) {
    gdActionBtn.addEventListener('click', function () {
      if (modalMode === 'config') {
        var cid = gdClientIdInput ? gdClientIdInput.value.trim() : '';
        if (!cid) {
          showToast('Please enter a valid Google OAuth Client ID', 'error');
          return;
        }
        try { localStorage.setItem(STORAGE_CLIENT_ID, cid); } catch (_) {}
        var cb = pendingAfterConfig;
        closeModal();
        showToast('Google Drive Client ID saved', 'success', 2000);
        if (typeof cb === 'function') cb();
      } else if (modalMode === 'save') {
        var rawName = gdSaveNameInput ? gdSaveNameInput.value.trim() : '';
        if (!rawName) rawName = 'Untitled';
        rawName = rawName.replace(/\.(mmpz|mmp)$/i, '') + '.' + selectedSaveExt;
        closeModal();
        performDriveUpload(rawName, null);
      }
    });
  }

  function clampBpm(bpm) {
    var n = Math.round(Number(bpm) || 140);
    if (n < 10) return 10;
    if (n > 999) return 999;
    return n;
  }

  function renderTempoPopover() {
    if (tempoReadoutEl) {
      var shown = tempoEntryDigits.length > 0 ? tempoEntryDigits : String(state.tempo);
      tempoReadoutEl.innerHTML = '';
      tempoReadoutEl.appendChild(document.createTextNode(shown));
      var unit = document.createElement('span');
      unit.textContent = 'BPM';
      tempoReadoutEl.appendChild(unit);
    }
    if (tempoEntryHintEl) {
      if (tempoEntryDigits.length > 0) {
        var parsed = parseInt(tempoEntryDigits, 10);
        if (parsed >= 10 && parsed <= 999) {
          tempoEntryHintEl.textContent = 'Live: ' + parsed + ' BPM';
        } else {
          tempoEntryHintEl.textContent = 'Enter 10–999 BPM';
        }
      } else {
        tempoEntryHintEl.textContent = '';
      }
    }
    if (tempoSliderEl) {
      var sliderVal = Math.max(20, Math.min(300, state.tempo));
      if (parseInt(tempoSliderEl.value, 10) !== sliderVal) {
        tempoSliderEl.value = String(sliderVal);
      }
    }
    if (tempoPopoverEl) {
      var presets = tempoPopoverEl.querySelectorAll('[data-tempo-preset]');
      presets.forEach(function (btn) {
        var pv = parseInt(btn.getAttribute('data-tempo-preset'), 10);
        btn.classList.toggle('active', pv === state.tempo);
      });
    }
  }

  function applyTempo(bpm, clearEntry) {
    var clamped = clampBpm(bpm);
    state.tempo = clamped;
    if (clearEntry) tempoEntryDigits = '';
    renderTempoPopover();
    callWasm('lmms_wasm_set_tempo', null, ['number'], [clamped]);
  }

  function openTempoPopover(bpm) {
    var startBpm = clampBpm(bpm !== undefined && bpm !== null ? bpm : state.tempo);
    tempoOpen = true;
    tempoInitialBpm = startBpm;
    state.tempo = startBpm;
    tempoEntryDigits = '';
    tapTimes = [];
    renderTempoPopover();
    if (tempoPopoverEl) {
      tempoPopoverEl.classList.add('open');
    }
  }

  function closeTempoPopover(revert) {
    if (revert) {
      applyTempo(tempoInitialBpm, true);
    }
    tempoOpen = false;
    tempoEntryDigits = '';
    if (tempoPopoverEl) {
      tempoPopoverEl.classList.remove('open');
    }
  }

  if (tempoPopoverEl) {
    tempoPopoverEl.addEventListener('click', function (e) {
      if (e.target === tempoPopoverEl) {
        closeTempoPopover(false);
      }
    });
    tempoPopoverEl.querySelectorAll('[data-tempo-step]').forEach(function (btn) {
      btn.addEventListener('click', function () {
        var delta = parseInt(btn.getAttribute('data-tempo-step'), 10) || 0;
        applyTempo(state.tempo + delta, true);
      });
    });
    tempoPopoverEl.querySelectorAll('[data-tempo-preset]').forEach(function (btn) {
      btn.addEventListener('click', function () {
        var val = parseInt(btn.getAttribute('data-tempo-preset'), 10);
        applyTempo(val, true);
      });
    });
    tempoPopoverEl.querySelectorAll('[data-tempo-digit]').forEach(function (btn) {
      btn.addEventListener('click', function () {
        var d = btn.getAttribute('data-tempo-digit');
        if (tempoEntryDigits.length >= 3) {
          tempoEntryDigits = d;
        } else if (tempoEntryDigits === '0') {
          tempoEntryDigits = d;
        } else {
          tempoEntryDigits += d;
        }
        var parsed = parseInt(tempoEntryDigits, 10);
        if (parsed >= 10 && parsed <= 999) {
          applyTempo(parsed, false);
        } else {
          renderTempoPopover();
        }
      });
    });
    tempoPopoverEl.querySelectorAll('[data-tempo-fn]').forEach(function (btn) {
      btn.addEventListener('click', function () {
        var fn = btn.getAttribute('data-tempo-fn');
        if (fn === 'clear') {
          tempoEntryDigits = '';
          renderTempoPopover();
        } else if (fn === 'back') {
          tempoEntryDigits = tempoEntryDigits.slice(0, -1);
          var parsed = parseInt(tempoEntryDigits, 10);
          if (tempoEntryDigits.length > 0 && parsed >= 10 && parsed <= 999) {
            applyTempo(parsed, false);
          } else {
            renderTempoPopover();
          }
        }
      });
    });
  }
  if (tempoSliderEl) {
    tempoSliderEl.addEventListener('input', function () {
      applyTempo(parseInt(tempoSliderEl.value, 10), true);
    });
  }
  if (tempoTapBtn) {
    tempoTapBtn.addEventListener('click', function () {
      var now = performance.now();
      if (tapTimes.length > 0 && (now - tapTimes[tapTimes.length - 1]) > 2000) {
        tapTimes = [];
      }
      tapTimes.push(now);
      if (tapTimes.length > 5) {
        tapTimes.shift();
      }
      if (tapTimes.length >= 2) {
        var total = 0;
        for (var i = 1; i < tapTimes.length; i++) {
          total += (tapTimes[i] - tapTimes[i - 1]);
        }
        var avgMs = total / (tapTimes.length - 1);
        if (avgMs > 60) {
          applyTempo(Math.round(60000 / avgMs), true);
        }
      }
    });
  }
  if (tempoCloseBtn) {
    tempoCloseBtn.addEventListener('click', function () { closeTempoPopover(false); });
  }
  if (tempoCancelBtn) {
    tempoCancelBtn.addEventListener('click', function () { closeTempoPopover(true); });
  }
  if (tempoDoneBtn) {
    tempoDoneBtn.addEventListener('click', function () {
      if (tempoEntryDigits.length > 0) {
        var parsed = parseInt(tempoEntryDigits, 10);
        if (!isNaN(parsed)) {
          applyTempo(parsed, true);
        }
      }
      closeTempoPopover(false);
    });
  }

  // Initial render
  renderKeyboard();
  bindPianoPointerEvents();
  syncDockControls();

  window.lmmsStudio = {
    attachModule: function (mod) {
      state.module = mod;
      callWasm('lmms_wasm_request_state', null, [], []);
    },
    onNativeState: function (payload) {
      if (!payload || typeof payload !== 'object') return;
      state.playing = !!payload.playing;
      state.recording = !!payload.recording;
      state.recSnapArmed = !!payload.recSnapArmed;
      if (payload.snapDiv) state.snapDiv = payload.snapDiv;
      state.metronome = !!payload.metronome;
      state.countIn = !!payload.countIn;
      state.countInBeat = payload.countInBeat || 0;
      if (typeof payload.tempo === 'number' && payload.tempo >= 10 && payload.tempo <= 999) {
        state.tempo = Math.round(payload.tempo);
        if (tempoOpen && tempoEntryDigits.length === 0) {
          renderTempoPopover();
        }
      }
      if (payload.instrumentName) state.instrumentName = payload.instrumentName;
      if (payload.projectName) state.projectName = payload.projectName;
      syncDockControls();
    },
    togglePiano: function () {
      setPianoOpen(!state.pianoOpen);
    },
    setPianoOpen: setPianoOpen,
    openTempoPopover: openTempoPopover,
    setScale: function (scaleId, mode) {
      if (SCALES[scaleId]) state.scaleId = scaleId;
      if (mode === 'highlight' || mode === 'filter') state.scaleMode = mode;
      if (scaleSelectEl) scaleSelectEl.value = state.scaleId;
      renderKeyboard();
      syncDockControls();
    },
    saveToDrive: function () { saveToDrive(false); },
    openFromDrive: openFromDrive,
    getState: function () { return Object.assign({}, state); },
    showToast: showToast
  };
})();
