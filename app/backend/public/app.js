const apiClient = {
    token: localStorage.getItem('iot_token') || null,
    headers(extra = {}) {
        const h = Object.assign({ 'Content-Type': 'application/json' }, extra);
        if (this.token) h['Authorization'] = 'Bearer ' + this.token;
        return h;
    },
    async fetch(path, opts = {}) {
        opts.headers = opts.headers || this.headers();
        const res = await fetch(path, opts);
        if (res.status === 401) {
            showMsg('Unauthorized — please login', true);
        }
        return res;
    }
};

const el = document.getElementById('msg');
el.innerText = m;
el.style.color = isError ? '#b00020' : '#0b6b00';
}

apiClient.token = t;
if (t) localStorage.setItem('iot_token', t);
else localStorage.removeItem('iot_token');
document.getElementById('token').innerText = t || '(none)';
const btn = document.getElementById('btnLogout');
if (btn) btn.style.display = t ? 'inline-block' : 'none';
}

// Router and view renderers
function navigate() {
    const hash = location.hash || '#/devices';
    const app = document.getElementById('app');
    if (!app) return;
    if (hash.startsWith('#/register')) renderRegister(app);
    else if (hash.startsWith('#/login')) renderLogin(app);
    else renderDevicesView(app);
}

function renderRegister(root) {
    root.innerHTML = '';
    const h = document.createElement('h2'); h.innerText = 'Register';
    const user = document.createElement('input'); user.placeholder = 'username';
    const pass = document.createElement('input'); pass.type = 'password'; pass.placeholder = 'password';
    const btn = document.createElement('button'); btn.innerText = 'Register';
    btn.onclick = async () => {
        const res = await apiClient.fetch('/auth/register', { method: 'POST', body: JSON.stringify({ username: user.value, password: pass.value }) });
        const txt = await res.text(); showMsg('Register: ' + txt, false);
    };
    root.appendChild(h); root.appendChild(user); root.appendChild(pass); root.appendChild(btn);
}

function renderLogin(root) {
    root.innerHTML = '';
    const h = document.createElement('h2'); h.innerText = 'Login';
    const user = document.createElement('input'); user.placeholder = 'username';
    const pass = document.createElement('input'); pass.type = 'password'; pass.placeholder = 'password';
    const btn = document.createElement('button'); btn.innerText = 'Login';
    btn.onclick = async () => {
        const res = await apiClient.fetch('/auth/login', { method: 'POST', body: JSON.stringify({ username: user.value, password: pass.value }) });
        const j = await res.json();
        if (j.access_token) { setToken(j.access_token); showMsg('Logged in', false); location.hash = '#/devices'; }
        else showMsg('Login failed', true);
    };
    root.appendChild(h); root.appendChild(user); root.appendChild(pass); root.appendChild(btn);
}

function renderDevicesView(root) {
    root.innerHTML = '';
    // ensure authenticated
    if (!apiClient.token) { showMsg('Please login first', true); location.hash = '#/login'; return; }
    const header = document.createElement('div');
    header.style.display = 'flex'; header.style.justifyContent = 'space-between';
    const h = document.createElement('h2'); h.innerText = 'My Devices';
    const refresh = document.createElement('button'); refresh.innerText = 'Refresh'; refresh.onclick = listDevices;
    header.appendChild(h); header.appendChild(refresh);
    root.appendChild(header);

    const pairRow = document.createElement('div'); pairRow.className = 'form-row';
    const pairInput = document.createElement('input'); pairInput.placeholder = 'pair code';
    const pairBtn = document.createElement('button'); pairBtn.innerText = 'Pair'; pairBtn.onclick = async () => { const res = await apiClient.fetch('/devices/pair', { method: 'POST', body: JSON.stringify({ code: pairInput.value }) }); const j = await res.json(); showMsg(JSON.stringify(j), !!j.error); listDevices(); };
    pairRow.appendChild(pairInput); pairRow.appendChild(pairBtn);
    root.appendChild(pairRow);

    const listContainer = document.createElement('div'); listContainer.id = 'devices'; listContainer.className = 'devices';
    root.appendChild(listContainer);
    listDevices();
}

// initialize
window.addEventListener('hashchange', navigate);
document.addEventListener('DOMContentLoaded', () => { setToken(apiClient.token); navigate(); });

// auto-refresh every 8s when on devices route
setInterval(() => { if ((location.hash || '#/devices').startsWith('#/devices') && apiClient.token) listDevices(); }, 8000);

// logout wiring
document.addEventListener('DOMContentLoaded', () => {
    const out = document.getElementById('btnLogout');
    if (out) out.addEventListener('click', () => { setToken(null); showMsg('Logged out', false); location.hash = '#/login'; });
});
async function register() {
    const username = document.getElementById('user').value;
    const password = document.getElementById('pass').value;
    const res = await apiClient.fetch('/auth/register', {
        method: 'POST',
        body: JSON.stringify({ username, password }),
    });
    const txt = await res.text();
    showMsg('Register: ' + txt, false);
}

async function login() {
    const username = document.getElementById('user').value;
    const password = document.getElementById('pass').value;
    const res = await apiClient.fetch('/auth/login', {
        method: 'POST',
        body: JSON.stringify({ username, password }),
    });
    const j = await res.json();
    if (j.access_token) {
        setToken(j.access_token);
        showMsg('Logged in', false);
        listDevices();
    } else {
        showMsg('Login failed: ' + JSON.stringify(j), true);
    }
}

function logout() {
    setToken(null);
    showMsg('Logged out', false);
}

async function pairDevice() {
    const code = document.getElementById('pairCode').value;
    const res = await apiClient.fetch('/devices/pair', {
        method: 'POST',
        body: JSON.stringify({ code }),
    });
    const j = await res.json();
    if (j.error) showMsg('Pair failed: ' + j.error, true);
    else showMsg('Paired device ' + j.id, false);
    listDevices();
}

async function listDevices() {
    const res = await apiClient.fetch('/devices');
    const arr = await res.json();
    renderDevices(arr);
}

function renderDevices(arr) {
    const root = document.getElementById('devices');
    root.innerHTML = '';
    if (!Array.isArray(arr)) { root.innerText = JSON.stringify(arr); return; }
    arr.forEach(d => {
        const el = document.createElement('div');
        el.className = 'device';
        const left = document.createElement('div');
        left.innerHTML = `<div><strong>${d.id}</strong></div><div class="meta">owner: ${d.ownerId || '(none)'}</div>`;
        const right = document.createElement('div');

        const relayBtn = document.createElement('button');
        relayBtn.innerText = d.state.relay ? 'Turn Off' : 'Turn On';
        relayBtn.onclick = async () => {
            const res = await apiClient.fetch(`/devices/${d.id}/relay`, {
                method: 'PUT', body: JSON.stringify({ on: !d.state.relay }),
            });
            const s = await res.json();
            showMsg(JSON.stringify(s), false);
            listDevices();
        };

        const ledInput = document.createElement('input');
        ledInput.type = 'number'; ledInput.min = 0; ledInput.max = 255; ledInput.value = d.state.led || 0; ledInput.style.width = '80px';
        const ledBtn = document.createElement('button');
        ledBtn.innerText = 'Set LED';
        ledBtn.onclick = async () => {
            const b = Number(ledInput.value);
            const res = await apiClient.fetch(`/devices/${d.id}/led`, { method: 'PUT', body: JSON.stringify({ brightness: b }) });
            const s = await res.json();
            showMsg(JSON.stringify(s), false);
            listDevices();
        };

        const del = document.createElement('button'); del.className = 'secondary'; del.innerText = 'Delete';
        del.onclick = async () => {
            if (!confirm('Delete device ' + d.id + '?')) return;
            const res = await apiClient.fetch(`/devices/${d.id}`, { method: 'DELETE' });
            const r = await res.json();
            showMsg(JSON.stringify(r), false);
            listDevices();
        };

        right.appendChild(relayBtn);
        right.appendChild(ledInput);
        right.appendChild(ledBtn);
        right.appendChild(del);

        el.appendChild(left);
        el.appendChild(right);
        root.appendChild(el);
    });
}

// events
document.getElementById('btnRegister').onclick = register;
document.getElementById('btnLogin').onclick = login;
document.getElementById('btnLogout').onclick = logout;
document.getElementById('btnPair').onclick = pairDevice;
document.getElementById('btnRefresh').onclick = listDevices;

// init
setToken(apiClient.token);
if (apiClient.token) listDevices();

// auto-refresh every 8s
setInterval(() => { if (apiClient.token) listDevices(); }, 8000);

