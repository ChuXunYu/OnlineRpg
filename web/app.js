(() => {
  'use strict';

  // ===== 协议编解码（与 C++ Protocol::escapeParam / unescapeParam 1:1 对齐）=====
  function escapeParam(raw) {
    let out = '';
    for (let i = 0; i < raw.length; i++) {
      const c = raw[i];
      if (c === '\\') out += '\\\\';
      else if (c === '|') out += '\\|';
      else if (c === '\n') out += '\\n';
      else if (c === '\r') out += '\\r';
      else out += c;
    }
    return out;
  }

  function buildMessage(cmd, params = []) {
    if (!params.length) return cmd;
    return cmd + '|' + params.map((p) => escapeParam(String(p))).join('|');
  }

  function parseMessage(line) {
    const clean = line.replace(/\r?\n$/, '');
    if (!clean) return null;
    const fields = [];
    let cur = '';
    let escaped = false;
    for (let i = 0; i < clean.length; i++) {
      const c = clean[i];
      if (escaped) {
        if (c === 'n') cur += '\n';
        else if (c === 'r') cur += '\r';
        else cur += c;
        escaped = false;
      } else if (c === '\\') {
        escaped = true;
      } else if (c === '|') {
        fields.push(cur);
        cur = '';
      } else {
        cur += c;
      }
    }
    if (escaped) cur += '\\';
    fields.push(cur);
    return { cmd: fields[0], params: fields.slice(1) };
  }

  function escapeHtml(str) {
    return String(str)
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;');
  }

  const CLASS_ICONS = {
    Warrior: '🛡',
    Mage: '🔥',
    Assassin: '🗡',
    Paladin: '✨',
    Monster: '👹',
    Boss: '🐉',
  };

  const DUNGEON_ICONS = {
    goblin: '👺',
    orc: '🪓',
    lich: '❄️',
    dragon: '🐉',
  };

  // ===== 客户端状态 =====
  const state = {
    ws: null,
    connected: false,
    authenticated: false,
    username: '',
    className: 'Warrior',
    level: 1,
    gold: 60,
    selectedRegClass: 'Warrior',
    pendingAutoLogin: null,
    inBattle: false,
    myTurn: false,
    battleSnap: null,
    lastRewardLine: '',
    dungeons: [],
    shopItems: [],
  };

  // ===== DOM 快捷获取 =====
  const $ = (id) => document.getElementById(id);

  function showView(viewId) {
    document.querySelectorAll('.view').forEach((v) => v.classList.remove('active'));
    $(viewId).classList.add('active');
  }

  function showToast(text, type = 'info') {
    const box = $('toast-container');
    const el = document.createElement('div');
    el.className = `toast ${type}`;
    el.textContent = text;
    box.appendChild(el);
    setTimeout(() => {
      el.style.opacity = '0';
      el.style.transition = 'opacity 0.25s';
      setTimeout(() => el.remove(), 260);
    }, 3600);
  }

  function setWsStatus(status, text) {
    const pill = $('ws-status-pill');
    pill.className = `status-pill ${status}`;
    $('ws-status-text').textContent = text;
  }

  // ===== WebSocket 连接管理 =====
  function connectWs() {
    const proto = location.protocol === 'https:' ? 'wss:' : 'ws:';
    const wsUrl = `${proto}//${location.host}/ws`;
    setWsStatus('connecting', '正在连接服务器...');

    const ws = new WebSocket(wsUrl);
    state.ws = ws;

    ws.onopen = () => {
      state.connected = true;
      setWsStatus('connected', '已连接服务器');
    };

    ws.onmessage = (evt) => {
      const msg = parseMessage(evt.data);
      if (msg) handleServerMessage(msg.cmd, msg.params);
    };

    ws.onclose = () => {
      state.connected = false;
      setWsStatus('disconnected', '连接已断开，3 秒后尝试重连...');
      if (state.authenticated) {
        state.authenticated = false;
        state.inBattle = false;
        state.myTurn = false;
        showView('auth-view');
        showToast('与服务器断开连接', 'err');
      }
      setTimeout(connectWs, 3000);
    };

    ws.onerror = () => {
      setWsStatus('disconnected', '连接异常');
    };
  }

  function sendCmd(cmd, params = []) {
    if (!state.ws || state.ws.readyState !== WebSocket.OPEN) {
      showToast('尚未连接到服务器，请稍候重试', 'err');
      return false;
    }
    state.ws.send(buildMessage(cmd, params));
    return true;
  }

  // ===== 服务端消息分发 =====
  function handleServerMessage(cmd, params) {
    switch (cmd) {
      case 'S2C_RESPONSE': {
        const ok = params[0] === 'OK';
        const text = params[1] || '';
        showToast(text, ok ? 'ok' : 'err');
        if (ok && state.pendingAutoLogin && text.includes('注册成功')) {
          const { username, password } = state.pendingAutoLogin;
          state.pendingAutoLogin = null;
          sendCmd('C2S_LOGIN', [username, password]);
        } else if (!ok && state.pendingAutoLogin) {
          state.pendingAutoLogin = null;
        }
        if (ok && text.includes('购买')) {
          sendCmd('C2S_SHOP');
          sendCmd('C2S_PROFILE');
        }
        if (!ok && state.inBattle) {
          state.myTurn = true;
          updateTurnUi();
        }
        break;
      }

      case 'S2C_LOGIN_OK': {
        state.authenticated = true;
        state.username = params[0] || '';
        state.className = params[1] || 'Warrior';
        state.level = parseInt(params[2] || '1', 10);
        updateTopbar();
        showView('lobby-view');
        showToast(`欢迎回到艾尔德兰大陆，${state.username}！`, 'ok');
        refreshLobbyData();
        break;
      }

      case 'S2C_PANEL': {
        const title = params[0] || '';
        const body = params[1] || '';
        if (title.includes('副本')) renderDungeonsPanel(body);
        else if (title.includes('角色档案')) renderProfilePanel(body);
        else if (title.includes('商店')) renderShopPanel(body);
        else if (title.includes('排行榜')) renderRankPanel(body);
        else showToast(`${title}: ${body}`, 'info');
        break;
      }

      case 'S2C_LIST': {
        const raw = params[0] || '';
        const list = raw ? raw.split(',').map((s) => s.trim()).filter(Boolean) : [];
        renderOnlinePlayers(list);
        break;
      }

      case 'S2C_MSG': {
        appendChat(params[0] || '未知', params[1] || '');
        break;
      }

      case 'S2C_SYSTEM': {
        appendSystemChat(params[0] || '');
        break;
      }

      case 'S2C_INVITE': {
        const inviter = params[0] || '';
        if (inviter) showInviteCard(inviter);
        break;
      }

      case 'S2C_INV_RES': {
        showToast(`${params[0] || ''} ${params[1] || ''} 了你的 PvP 邀请`, 'info');
        break;
      }

      case 'S2C_BAT_START': {
        state.inBattle = true;
        state.myTurn = false;
        state.battleSnap = null;
        state.lastRewardLine = '';
        $('battle-log-feed').innerHTML = '';
        $('battle-result-modal').classList.add('hidden');
        showView('battle-view');
        appendBattleLog(`⚔ 战斗开始！对手：${params[0] || ''}（${params[1] || ''}）`);
        updateTurnUi();
        break;
      }

      case 'S2C_BAT_STATE': {
        handleBattleState(params);
        break;
      }

      case 'S2C_BAT_TURN': {
        state.myTurn = params[0] === 'YOUR_TURN';
        updateTurnUi();
        break;
      }

      case 'S2C_BAT_LOG': {
        const line = params[0] || '';
        if (line.includes('结算奖励')) {
          state.lastRewardLine = line;
        }
        appendBattleLog(line);
        break;
      }

      case 'S2C_BAT_END': {
        state.inBattle = false;
        state.myTurn = false;
        updateTurnUi();
        showBattleResultModal(params[0] || 'DRAW');
        break;
      }
    }
  }

  function updateTopbar() {
    $('nav-username').textContent = state.username;
    $('nav-class-badge').textContent = state.className;
    $('nav-level-badge').textContent = `Lv.${state.level}`;
    $('nav-class-icon').textContent = CLASS_ICONS[state.className] || '⚔';
    $('nav-gold').textContent = state.gold;
  }

  function refreshLobbyData() {
    sendCmd('C2S_DUNGEONS');
    sendCmd('C2S_PROFILE');
    sendCmd('C2S_SHOP');
    sendCmd('C2S_RANK');
    sendCmd('C2S_LIST');
  }

  // ===== 面板解析与渲染 =====
  function renderDungeonsPanel(body) {
    const lines = body.split('\n').filter((l) => l.trim());
    const dungeons = [];
    for (let i = 0; i < lines.length; i++) {
      const m = lines[i].match(/^\d+\.\s*\[([^\]]+)\]\s*(.+?)\s*—\s*首领：(.+?)\s*\(推荐 Lv\.(\d+)\)/);
      if (m) {
        const nextLine = lines[i + 1] || '';
        const r = nextLine.match(/奖励：(\d+)\s*EXP\s*\/\s*(\d+)\s*金币\s*\|\s*(.+)$/);
        dungeons.push({
          id: m[1],
          name: m[2],
          boss: m[3],
          recLv: parseInt(m[4], 10),
          exp: r ? parseInt(r[1], 10) : 0,
          gold: r ? parseInt(r[2], 10) : 0,
          desc: r ? r[3] : '',
        });
      }
    }
    state.dungeons = dungeons;

    const grid = $('dungeon-grid');
    grid.innerHTML = dungeons
      .map((d) => {
        const isBoss = d.id === 'dragon' || d.id === 'lich';
        return `
          <div class="dungeon-card glass-panel ${isBoss ? 'boss-tier' : ''}">
            <div>
              <div class="dungeon-top">
                <div>
                  <div class="dungeon-name">${escapeHtml(d.name)}</div>
                  <div class="dungeon-boss">首领：${escapeHtml(d.boss)}</div>
                </div>
                <span class="dungeon-icon">${DUNGEON_ICONS[d.id] || '🏰'}</span>
              </div>
              <p class="dungeon-desc" style="margin-top:8px;">${escapeHtml(d.desc)}</p>
            </div>
            <div>
              <div class="dungeon-rewards" style="margin-bottom:12px;">
                <span>🎯 推荐 Lv.${d.recLv}</span>
                <span>✨ +${d.exp} EXP</span>
                <span>🪙 +${d.gold} G</span>
              </div>
              <button class="btn ${isBoss ? 'btn-crimson' : 'btn-gold'} btn-block" data-enter-dungeon="${escapeHtml(d.id)}">
                ⚔ 挑战副本
              </button>
            </div>
          </div>
        `;
      })
      .join('');

    grid.querySelectorAll('[data-enter-dungeon]').forEach((btn) => {
      btn.addEventListener('click', () => {
        sendCmd('C2S_PVE', [btn.getAttribute('data-enter-dungeon')]);
      });
    });
  }

  function renderProfilePanel(body) {
    const lines = body.split('\n').filter((l) => l.trim());
    let lv = state.level, expCur = 0, expNeed = 100, gold = state.gold, wins = 0, losses = 0;
    let hp = 0, mp = 0, atk = 0, def = 0, spd = 0, crit = 0, dodge = 0;
    let weapon = '（未装备）', armor = '（未装备）', hpPot = 0, mpPot = 0;
    const skills = [];

    for (const line of lines) {
      const mLv = line.match(/等级：Lv\.(\d+)/);
      if (mLv) lv = parseInt(mLv[1], 10);
      const mExp = line.match(/经验：(\d+)\s*\/\s*(\d+)\s*\|\s*金币：(\d+)\s*G\s*\|\s*战绩：(\d+)\s*胜\s*(\d+)\s*负/);
      if (mExp) {
        expCur = parseInt(mExp[1], 10);
        expNeed = Math.max(1, parseInt(mExp[2], 10));
        gold = parseInt(mExp[3], 10);
        wins = parseInt(mExp[4], 10);
        losses = parseInt(mExp[5], 10);
      }
      const mAttr = line.match(/HP\s*(\d+)\s*\|\s*MP\s*(\d+)\s*\|\s*攻击\s*(\d+)\s*\|\s*防御\s*(\d+)\s*\|\s*速度\s*(\d+)\s*\|\s*暴击\s*(\d+)%\s*\|\s*闪避\s*(\d+)%/);
      if (mAttr) {
        hp = mAttr[1]; mp = mAttr[2]; atk = mAttr[3]; def = mAttr[4];
        spd = mAttr[5]; crit = mAttr[6]; dodge = mAttr[7];
      }
      if (line.startsWith('武器：')) weapon = line.slice(3);
      if (line.startsWith('防具：')) armor = line.slice(3);
      const mBag = line.match(/生命药水\s*x(\d+)\s*\|\s*魔法药水\s*x(\d+)/);
      if (mBag) { hpPot = mBag[1]; mpPot = mBag[2]; }
      const mSk = line.match(/^\s*\[(\d+)\]\s*(.+?)\s*\((.+?)\)\s*-\s*(.+)$/);
      if (mSk) skills.push({ idx: mSk[1], name: mSk[2], meta: mSk[3], desc: mSk[4] });
    }

    state.level = lv;
    state.gold = gold;
    updateTopbar();

    const expPct = Math.min(100, Math.round((expCur / expNeed) * 100));
    $('profile-content').innerHTML = `
      <div class="glass-panel" style="padding:18px;">
        <div class="bar-label">
          <span><strong>Lv.${lv} ${escapeHtml(state.username)}</strong> · 战绩 ${wins} 胜 / ${losses} 负</span>
          <span class="num">EXP ${expCur} / ${expNeed} (${expPct}%)</span>
        </div>
        <div class="progress-track"><div class="progress-fill exp-fill" style="width:${expPct}%"></div></div>
      </div>

      <div class="stat-grid">
        <div class="stat-box"><div class="label">最大生命 HP</div><div class="val">${hp}</div></div>
        <div class="stat-box"><div class="label">最大魔法 MP</div><div class="val">${mp}</div></div>
        <div class="stat-box"><div class="label">攻击力 ATK</div><div class="val">${atk}</div></div>
        <div class="stat-box"><div class="label">防御力 DEF</div><div class="val">${def}</div></div>
        <div class="stat-box"><div class="label">速度 SPD</div><div class="val">${spd}</div></div>
        <div class="stat-box"><div class="label">暴击率 CRIT</div><div class="val">${crit}%</div></div>
        <div class="stat-box"><div class="label">闪避率 DODGE</div><div class="val">${dodge}%</div></div>
        <div class="stat-box"><div class="label">药水储备</div><div class="val">🧪${hpPot} / 💧${mpPot}</div></div>
      </div>

      <div class="equip-row">
        <div class="glass-panel" style="padding:14px;">
          <div style="font-size:12px;color:var(--text-muted);margin-bottom:4px;">⚔ 当前装备武器</div>
          <div style="font-weight:700;color:var(--gold-bright);">${escapeHtml(weapon)}</div>
        </div>
        <div class="glass-panel" style="padding:14px;">
          <div style="font-size:12px;color:var(--text-muted);margin-bottom:4px;">🛡 当前装备防具</div>
          <div style="font-weight:700;color:#93c5fd;">${escapeHtml(armor)}</div>
        </div>
      </div>

      <div class="skill-list-grid">
        ${skills
          .map(
            (s) => `
          <div class="skill-info-card">
            <h4>[${s.idx}] ${escapeHtml(s.name)} <span style="font-size:12px;color:var(--text-muted);font-weight:500;">(${escapeHtml(s.meta)})</span></h4>
            <p>${escapeHtml(s.desc)}</p>
          </div>`
          )
          .join('')}
      </div>
    `;
  }

  function renderShopPanel(body) {
    const lines = body.split('\n').filter((l) => l.trim());
    const items = [];
    for (const line of lines) {
      const mGold = line.match(/当前持有金币：(\d+)\s*G/);
      if (mGold) {
        state.gold = parseInt(mGold[1], 10);
        $('shop-gold').textContent = state.gold;
        updateTopbar();
      }
      const mItem = line.match(/^\s*\[([^\]]+)\]\s*(.+?)\s*\((.+?)\)\s*-\s*(\d+)\s*G\s*\|\s*(.+)$/);
      if (mItem) {
        items.push({
          id: mItem[1],
          name: mItem[2],
          tag: mItem[3],
          price: parseInt(mItem[4], 10),
          desc: mItem[5],
        });
      }
    }
    state.shopItems = items;

    const container = $('shop-content');
    container.innerHTML = items
      .map((it) => {
        const icon = it.tag === '消耗品' ? '🧪' : it.tag === '武器' ? '⚔' : '🛡';
        const canAfford = state.gold >= it.price;
        return `
          <div class="shop-card glass-panel">
            <div>
              <div class="shop-card-head">
                <span class="shop-item-name">${icon} ${escapeHtml(it.name)} <span class="badge badge-class">${escapeHtml(it.tag)}</span></span>
                <span class="shop-item-price">🪙 ${it.price} G</span>
              </div>
              <p class="shop-item-desc" style="margin-top:6px;">${escapeHtml(it.desc)}</p>
            </div>
            <button class="btn ${canAfford ? 'btn-gold' : 'btn-ghost'} btn-sm btn-block" data-buy-item="${escapeHtml(it.id)}" ${canAfford ? '' : 'disabled'}>
              ${canAfford ? (it.tag === '消耗品' ? '购买 1 瓶' : '购买并装备') : '金币不足'}
            </button>
          </div>
        `;
      })
      .join('');

    container.querySelectorAll('[data-buy-item]').forEach((btn) => {
      btn.addEventListener('click', () => {
        sendCmd('C2S_BUY', [btn.getAttribute('data-buy-item')]);
      });
    });
  }

  function renderRankPanel(body) {
    const lines = body.split('\n').filter((l) => l.trim());
    const rows = [];
    for (const line of lines) {
      const m = line.match(/^#(\d+)\s+(.+?)\s+\((\w+)\s+Lv\.(\d+)\)\s*-\s*(\d+)胜\/(\d+)负\s*\|\s*(\d+)\s*G/);
      if (m) {
        rows.push({
          rank: parseInt(m[1], 10),
          name: m[2],
          cls: m[3],
          lv: m[4],
          wins: m[5],
          losses: m[6],
          gold: m[7],
        });
      }
    }

    if (!rows.length) {
      $('rank-content').innerHTML = '<div class="empty-hint">暂无排行数据</div>';
      return;
    }

    $('rank-content').innerHTML = `
      <table class="rank-table">
        <thead>
          <tr><th>排名</th><th>冒险者</th><th>职业</th><th>等级</th><th>战绩</th><th>金币</th></tr>
        </thead>
        <tbody>
          ${rows
            .map((r) => {
              const medal = r.rank === 1 ? '🥇' : r.rank === 2 ? '🥈' : r.rank === 3 ? '🥉' : `#${r.rank}`;
              const rCls = r.rank <= 3 ? `rank-${r.rank}` : '';
              return `
                <tr>
                  <td class="rank-num ${rCls}">${medal}</td>
                  <td><strong>${escapeHtml(r.name)}</strong></td>
                  <td><span class="badge badge-class">${CLASS_ICONS[r.cls] || ''} ${escapeHtml(r.cls)}</span></td>
                  <td><span class="badge badge-level">Lv.${r.lv}</span></td>
                  <td>${r.wins} 胜 / ${r.losses} 负</td>
                  <td style="color:var(--gold-bright);font-weight:700;">${r.gold} G</td>
                </tr>`;
            })
            .join('')}
        </tbody>
      </table>
    `;
  }

  function renderOnlinePlayers(players) {
    const listEl = $('online-players-list');
    if (!players.length) {
      listEl.innerHTML = '<div class="empty-hint">当前大厅暂无其他在线玩家</div>';
      return;
    }
    listEl.innerHTML = players
      .map((p) => {
        const isMe = p === state.username;
        return `
          <div class="player-row">
            <span>🟢 ${escapeHtml(p)} ${isMe ? '<span style="color:var(--text-muted);font-size:11px;">(你)</span>' : ''}</span>
            ${isMe ? '' : `<button class="btn btn-gold btn-xs" data-invite="${escapeHtml(p)}">⚔ 决斗</button>`}
          </div>`;
      })
      .join('');

    listEl.querySelectorAll('[data-invite]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const target = btn.getAttribute('data-invite');
        sendCmd('C2S_INVITE', [target]);
        showToast(`已向 ${target} 发送 PvP 决斗邀请`, 'info');
      });
    });
  }

  function appendChat(sender, text) {
    const box = $('chat-messages');
    const div = document.createElement('div');
    div.className = 'chat-line';
    div.innerHTML = `<span class="chat-sender">${escapeHtml(sender)}:</span>${escapeHtml(text)}`;
    box.appendChild(div);
    box.scrollTop = box.scrollHeight;
  }

  function appendSystemChat(text) {
    const box = $('chat-messages');
    const div = document.createElement('div');
    div.className = 'chat-system';
    div.textContent = `[系统] ${text}`;
    box.appendChild(div);
    box.scrollTop = box.scrollHeight;
  }

  function showInviteCard(inviter) {
    const box = $('invite-container');
    const card = document.createElement('div');
    card.className = 'invite-card';
    card.innerHTML = `
      <h4>⚔ 收到 PvP 决斗邀请</h4>
      <p><strong>${escapeHtml(inviter)}</strong> 邀请你前往竞技场一决高下！</p>
      <div class="invite-actions">
        <button class="btn btn-gold btn-sm" data-ans="yes">接受决斗</button>
        <button class="btn btn-ghost btn-sm" data-ans="no">拒绝</button>
      </div>
    `;
    card.querySelectorAll('[data-ans]').forEach((btn) => {
      btn.addEventListener('click', () => {
        sendCmd('C2S_INVITE_RSP', [inviter, btn.getAttribute('data-ans')]);
        card.remove();
      });
    });
    box.appendChild(card);
  }

  // ===== 战斗状态与 HUD 渲染 =====
  function handleBattleState(p) {
    if (p.length < 21) return;
    const prev = state.battleSnap;
    const snap = {
      myName: p[0], myClass: p[1], myLv: parseInt(p[2], 10) || 1,
      myHp: parseInt(p[3], 10) || 0, myMaxHp: Math.max(1, parseInt(p[4], 10) || 1),
      myMp: parseInt(p[5], 10) || 0, myMaxMp: Math.max(1, parseInt(p[6], 10) || 1),
      myRes: p[7] || '', myTags: p[8] || '',
      oppName: p[9], oppClass: p[10], oppLv: parseInt(p[11], 10) || 1,
      oppHp: parseInt(p[12], 10) || 0, oppMaxHp: Math.max(1, parseInt(p[13], 10) || 1),
      oppMp: parseInt(p[14], 10) || 0, oppMaxMp: Math.max(1, parseInt(p[15], 10) || 1),
      oppRes: p[16] || '', oppTags: p[17] || '',
      hpPotions: parseInt(p[18], 10) || 0,
      mpPotions: parseInt(p[19], 10) || 0,
      skills: [],
    };

    if (p[20]) {
      for (const seg of p[20].split(';')) {
        if (!seg) continue;
        const parts = seg.split(':');
        if (parts.length >= 5) {
          snap.skills.push({
            index: parseInt(parts[0], 10) || 0,
            name: parts[1],
            cost: parts[2],
            cd: parseInt(parts[3], 10) || 0,
            usable: parts[4] === '1',
          });
        }
      }
    }

    state.battleSnap = snap;

    if (prev && snap.myHp < prev.myHp) triggerShake('hero-combatant');
    if (prev && snap.oppHp < prev.oppHp) triggerShake('opp-combatant');

    renderBattleHud(snap);
  }

  function triggerShake(elId) {
    const el = $(elId);
    el.classList.remove('hit-shake');
    void el.offsetWidth;
    el.classList.add('hit-shake');
  }

  function renderStatusChips(containerId, rawTags) {
    const el = $(containerId);
    if (!rawTags || !rawTags.trim()) {
      el.innerHTML = '';
      return;
    }
    const matches = rawTags.match(/\[[^\]]+\]/g) || [rawTags];
    el.innerHTML = matches.map((t) => `<span class="status-chip">${escapeHtml(t)}</span>`).join('');
  }

  function renderBattleHud(s) {
    $('bat-my-avatar').textContent = CLASS_ICONS[s.myClass] || '⚔';
    $('bat-my-name').textContent = s.myName;
    $('bat-my-lv').textContent = `Lv.${s.myLv}`;
    $('bat-my-class').textContent = s.myClass;
    $('bat-my-res').textContent = s.myRes;
    $('bat-my-hp-text').textContent = `${s.myHp} / ${s.myMaxHp}`;
    $('bat-my-hp-bar').style.width = `${Math.max(0, Math.min(100, (s.myHp / s.myMaxHp) * 100))}%`;
    $('bat-my-mp-text').textContent = `${s.myMp} / ${s.myMaxMp}`;
    $('bat-my-mp-bar').style.width = `${Math.max(0, Math.min(100, (s.myMp / s.myMaxMp) * 100))}%`;
    renderStatusChips('bat-my-tags', s.myTags);

    $('bat-opp-avatar').textContent = CLASS_ICONS[s.oppClass] || '👹';
    $('bat-opp-name').textContent = s.oppName;
    $('bat-opp-lv').textContent = `Lv.${s.oppLv}`;
    $('bat-opp-class').textContent = s.oppClass;
    $('bat-opp-res').textContent = s.oppRes;
    $('bat-opp-hp-text').textContent = `${s.oppHp} / ${s.oppMaxHp}`;
    $('bat-opp-hp-bar').style.width = `${Math.max(0, Math.min(100, (s.oppHp / s.oppMaxHp) * 100))}%`;
    $('bat-opp-mp-text').textContent = `${s.oppMp} / ${s.oppMaxMp}`;
    $('bat-opp-mp-bar').style.width = `${Math.max(0, Math.min(100, (s.oppMp / s.oppMaxMp) * 100))}%`;
    renderStatusChips('bat-opp-tags', s.oppTags);

    $('bat-hp-pot-count').textContent = `剩余 x${s.hpPotions}`;
    $('bat-mp-pot-count').textContent = `剩余 x${s.mpPotions}`;

    const skillBox = $('skill-buttons');
    skillBox.innerHTML = s.skills
      .map((sk) => {
        const disabled = !state.myTurn || sk.cd > 0 || !sk.usable;
        const statusHtml =
          sk.cd > 0
            ? `<span class="cd-badge">冷却 ${sk.cd} 回合</span>`
            : !sk.usable
            ? `<span class="act-meta">资源不足</span>`
            : `<span class="act-meta">${escapeHtml(sk.cost)}</span>`;
        return `
          <button class="action-btn" type="button" data-skill-idx="${sk.index}" ${disabled ? 'disabled' : ''}>
            <span class="hotkey">${sk.index}</span>
            <span class="act-name">${escapeHtml(sk.name)}</span>
            ${statusHtml}
          </button>`;
      })
      .join('');

    skillBox.querySelectorAll('[data-skill-idx]').forEach((btn) => {
      btn.addEventListener('click', () => {
        castSkill(btn.getAttribute('data-skill-idx'));
      });
    });

    $('btn-hp-potion').disabled = !state.myTurn || s.hpPotions <= 0;
    $('btn-mp-potion').disabled = !state.myTurn || s.mpPotions <= 0;
  }

  function updateTurnUi() {
    const banner = $('turn-banner');
    if (state.myTurn) {
      banner.className = 'turn-banner your-turn';
      banner.textContent = '⚡ 轮到你的回合！请选择技能或药水';
    } else {
      banner.className = 'turn-banner waiting';
      banner.textContent = '⏳ 等待对手行动...';
    }
    if (state.battleSnap) {
      renderBattleHud(state.battleSnap);
    }
  }

  function castSkill(skillIndex) {
    if (!state.inBattle || !state.myTurn) return;
    if (sendCmd('C2S_ACTION', [String(skillIndex), 'opponent'])) {
      state.myTurn = false;
      updateTurnUi();
    }
  }

  function usePotion(potionId) {
    if (!state.inBattle || !state.myTurn) return;
    if (sendCmd('C2S_ACTION', ['ITEM', potionId])) {
      state.myTurn = false;
      updateTurnUi();
    }
  }

  function appendBattleLog(text) {
    const feed = $('battle-log-feed');
    const div = document.createElement('div');
    let cls = 'log-entry';
    if (text.includes('暴击')) cls += ' crit';
    else if (text.includes('回复') || text.includes('再生')) cls += ' heal';
    else if (text.includes('结算奖励') || text.includes('升级')) cls += ' reward';
    div.className = cls;
    div.textContent = `• ${text}`;
    feed.appendChild(div);
    feed.scrollTop = feed.scrollHeight;
  }

  function showBattleResultModal(result) {
    const modal = $('battle-result-modal');
    if (result === 'WIN') {
      $('result-icon').textContent = '🏆';
      $('result-title').textContent = '战斗胜利！';
    } else if (result === 'LOSE') {
      $('result-icon').textContent = '💀';
      $('result-title').textContent = '战斗失败';
    } else {
      $('result-icon').textContent = '⚖️';
      $('result-title').textContent = '战斗平局';
    }
    $('result-summary').textContent = state.lastRewardLine || '战果已自动保存至角色档案。';
    modal.classList.remove('hidden');
  }

  // ===== 事件绑定 =====
  document.querySelectorAll('.auth-tab').forEach((tab) => {
    tab.addEventListener('click', () => {
      document.querySelectorAll('.auth-tab').forEach((t) => t.classList.remove('active'));
      document.querySelectorAll('.auth-form').forEach((f) => f.classList.remove('active'));
      tab.classList.add('active');
      const target = tab.getAttribute('data-auth-tab');
      $(target === 'login' ? 'login-form' : 'register-form').classList.add('active');
    });
  });

  document.querySelectorAll('#class-grid .class-card').forEach((card) => {
    card.addEventListener('click', () => {
      document.querySelectorAll('#class-grid .class-card').forEach((c) => c.classList.remove('selected'));
      card.classList.add('selected');
      state.selectedRegClass = card.getAttribute('data-class');
    });
  });

  $('login-form').addEventListener('submit', (e) => {
    e.preventDefault();
    const u = $('login-username').value.trim();
    const p = $('login-password').value;
    if (!u || !p) return;
    sendCmd('C2S_LOGIN', [u, p]);
  });

  $('register-form').addEventListener('submit', (e) => {
    e.preventDefault();
    const u = $('reg-username').value.trim();
    const p = $('reg-password').value;
    if (!u || !p) return;
    state.pendingAutoLogin = { username: u, password: p };
    sendCmd('C2S_REG', [u, p, state.selectedRegClass]);
  });

  document.querySelectorAll('.nav-tab').forEach((tab) => {
    tab.addEventListener('click', () => {
      document.querySelectorAll('.nav-tab').forEach((t) => t.classList.remove('active'));
      document.querySelectorAll('.lobby-panel').forEach((p) => p.classList.remove('active'));
      tab.classList.add('active');
      const key = tab.getAttribute('data-lobby-tab');
      $(`tab-${key}`).classList.add('active');
      if (key === 'dungeons') sendCmd('C2S_DUNGEONS');
      if (key === 'profile') sendCmd('C2S_PROFILE');
      if (key === 'shop') sendCmd('C2S_SHOP');
      if (key === 'rank') sendCmd('C2S_RANK');
    });
  });

  $('btn-refresh-dungeons').addEventListener('click', () => sendCmd('C2S_DUNGEONS'));
  $('btn-refresh-profile').addEventListener('click', () => sendCmd('C2S_PROFILE'));
  $('btn-refresh-rank').addEventListener('click', () => sendCmd('C2S_RANK'));
  $('btn-refresh-players').addEventListener('click', () => sendCmd('C2S_LIST'));

  $('btn-logout').addEventListener('click', () => {
    sendCmd('C2S_LOGOUT');
    state.authenticated = false;
    showView('auth-view');
  });

  $('chat-form').addEventListener('submit', (e) => {
    e.preventDefault();
    const input = $('chat-input');
    const text = input.value.trim();
    if (!text) return;
    if (sendCmd('C2S_CHAT', [text])) {
      appendChat(state.username, text);
      input.value = '';
    }
  });

  $('btn-hp-potion').addEventListener('click', () => usePotion('hp_potion'));
  $('btn-mp-potion').addEventListener('click', () => usePotion('mp_potion'));

  $('btn-return-lobby').addEventListener('click', () => {
    $('battle-result-modal').classList.add('hidden');
    showView('lobby-view');
    refreshLobbyData();
  });

  // 战斗键盘快捷键
  window.addEventListener('keydown', (e) => {
    if (!state.inBattle || !state.myTurn) return;
    if (document.activeElement && ['INPUT', 'TEXTAREA'].includes(document.activeElement.tagName)) return;
    if (['0', '1', '2', '3'].includes(e.key)) {
      castSkill(e.key);
    } else if (e.key === 'h' || e.key === 'H') {
      usePotion('hp_potion');
    } else if (e.key === 'm' || e.key === 'M') {
      usePotion('mp_potion');
    }
  });

  connectWs();
})();
