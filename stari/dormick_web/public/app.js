// Globalne varijable
let ws;
let myUsername = null;
let currentChannelId = null;
let localStream = null;
const peers = {}; // username -> RTCPeerConnection

// DOM Elementi
const loginScreen = document.getElementById('login-screen');
const appScreen = document.getElementById('app-screen');
const channelListEl = document.getElementById('channelListEl');
const chatArea = document.getElementById('chatArea');
const chatInput = document.getElementById('chatInput');
const sendBtn = document.getElementById('sendBtn');
const voiceControls = document.getElementById('voiceControls');
const audioContainer = document.getElementById('audio-container');

// Konfiguracija za WebRTC
const rtcConfig = {
    iceServers: [
        { urls: 'stun:stun.l.google.com:19302' },
        { urls: 'stun:stun1.l.google.com:19302' }
    ]
};

// 1. Spajanje na WebSocket Server
function connectWebSocket() {
    const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
    ws = new WebSocket(`${protocol}//${window.location.host}`);

    ws.onopen = () => console.log('Spojeno na Signaling Server');
    
    ws.onmessage = async (event) => {
        const msg = JSON.parse(event.data);
        await handleServerMessage(msg);
    };

    ws.onclose = () => {
        alert("Veza sa serverom prekinuta!");
        window.location.reload();
    };
}

// 2. Obrada poruka sa servera
async function handleServerMessage(msg) {
    switch (msg.type) {
        case 'login_success':
            myUsername = msg.username;
            document.getElementById('myUsernameDisplay').innerText = myUsername;
            loginScreen.style.display = 'none';
            appScreen.style.display = 'block';
            break;
            
        case 'channel_list':
            renderChannels(msg.channels);
            break;

        case 'joined_channel':
            currentChannelId = msg.channelId;
            document.getElementById('currentChannelName').innerText = msg.channelName;
            chatInput.disabled = false;
            sendBtn.disabled = false;
            chatArea.innerHTML = '';
            appendSystemMessage(`Ušli ste u kanal: ${msg.channelName}`);
            
            // Pokreni svoj mikrofon ČIM UĐEŠ U KANAL
            await startVoice();
            break;

        case 'chat_message':
            appendMessage(msg.username, msg.time, msg.text);
            break;

        case 'user_joined':
            appendSystemMessage(`${msg.username} se pridružio kanalu.`);
            // Čekamo malo da novi korisnik dobije mikrofon, pa ga mi zovemo
            setTimeout(() => {
                if (localStream) {
                    initiateCall(msg.username);
                }
            }, 1000);
            break;

        case 'user_left':
            appendSystemMessage(`${msg.username} je napustio kanal.`);
            closePeerConnection(msg.username);
            break;

        // --- WebRTC Signaling poruke ---
        case 'webrtc_offer':
            await handleReceiveOffer(msg.sender, msg.offer);
            break;

        case 'webrtc_answer':
            await handleReceiveAnswer(msg.sender, msg.answer);
            break;

        case 'ice_candidate':
            await handleReceiveIceCandidate(msg.sender, msg.candidate);
            break;
    }
}

// 3. UI Akcije
function login() {
    const username = document.getElementById('usernameInput').value.trim();
    if (username.length > 0) {
        connectWebSocket();
        setTimeout(() => {
            if (ws.readyState === WebSocket.OPEN) {
                ws.send(JSON.stringify({ type: 'login', username }));
            }
        }, 500);
    }
}

function joinChannel(id) {
    if (currentChannelId === id) return;
    
    // Zatvori sve stare WebRTC konekcije ako mijenjamo kanal
    for (let user in peers) {
        closePeerConnection(user);
    }

    ws.send(JSON.stringify({ type: 'join_channel', channelId: id }));
}

function sendMessage() {
    const text = chatInput.value.trim();
    if (text.length > 0) {
        ws.send(JSON.stringify({ type: 'chat_message', text }));
        chatInput.value = '';
    }
}

function disconnectVoice() {
    for (let user in peers) {
        closePeerConnection(user);
    }
    if (localStream) {
        localStream.getTracks().forEach(track => track.stop());
        localStream = null;
    }
    voiceControls.classList.remove('active');
    appendSystemMessage("Glasovni poziv prekinut.");
    
    // Napusti kanal na serveru
    currentChannelId = null;
    document.getElementById('currentChannelName').innerText = "Odaberite kanal";
}

// 4. Prikaz UI elemenata
function renderChannels(channels) {
    channelListEl.innerHTML = '';
    channels.forEach(c => {
        const div = document.createElement('div');
        div.className = `channel ${c.id === currentChannelId ? 'active' : ''}`;
        div.onclick = () => joinChannel(c.id);
        
        const title = document.createElement('div');
        title.innerText = `# ${c.name}`;
        div.appendChild(title);

        if (c.users.length > 0) {
            const usersDiv = document.createElement('div');
            usersDiv.className = 'channel-users';
            usersDiv.innerText = `👥 ${c.users.join(', ')}`;
            div.appendChild(usersDiv);
        }

        channelListEl.appendChild(div);
    });
}

function appendMessage(sender, time, text) {
    const div = document.createElement('div');
    div.className = 'message';
    div.innerHTML = `
        <div class="message-header">
            <span class="message-sender">${sender}</span>
            <span class="message-time">${time}</span>
        </div>
        <div class="message-text">${text}</div>
    `;
    chatArea.appendChild(div);
    chatArea.scrollTop = chatArea.scrollHeight;
}

function appendSystemMessage(text) {
    const div = document.createElement('div');
    div.className = 'message system';
    div.innerText = text;
    chatArea.appendChild(div);
    chatArea.scrollTop = chatArea.scrollHeight;
}

// ==========================================
// WebRTC LOGIKA - FULL MESH NETWORK
// ==========================================

async function startVoice() {
    try {
        if (!localStream) {
            localStream = await navigator.mediaDevices.getUserMedia({ audio: true, video: false });
            voiceControls.classList.add('active');
            console.log("Mikrofon aktiviran.");
        }
    } catch (e) {
        alert("Nije moguće pristupiti mikrofonu! Provjerite dozvole pretraživača.");
        console.error(e);
    }
}

function createPeerConnection(targetUsername) {
    const pc = new RTCPeerConnection(rtcConfig);

    // 1. Dodaj naš mikrofon (localStream) tako da ga druga strana čuje
    if (localStream) {
        localStream.getTracks().forEach(track => {
            pc.addTrack(track, localStream);
        });
    }

    // 2. Kada pronađemo mrežnu putanju, pošalji je preko WebSocketa
    pc.onicecandidate = (event) => {
        if (event.candidate) {
            ws.send(JSON.stringify({
                type: 'ice_candidate',
                target: targetUsername,
                candidate: event.candidate
            }));
        }
    };

    // 3. Kada primimo tuđi zvuk, puštamo ga
    pc.ontrack = (event) => {
        console.log(`Dobio audio track od: ${targetUsername}`);
        let audioEl = document.getElementById(`audio-${targetUsername}`);
        if (!audioEl) {
            audioEl = document.createElement('audio');
            audioEl.id = `audio-${targetUsername}`;
            audioEl.autoplay = true;
            audioContainer.appendChild(audioEl);
        }
        audioEl.srcObject = event.streams[0];
    };

    peers[targetUsername] = pc;
    return pc;
}

// MI ZOVIEMO NOVOG KORISNIKA
async function initiateCall(targetUsername) {
    console.log(`Kreiram Offer za: ${targetUsername}`);
    const pc = createPeerConnection(targetUsername);
    
    const offer = await pc.createOffer();
    await pc.setLocalDescription(offer);

    ws.send(JSON.stringify({
        type: 'webrtc_offer',
        target: targetUsername,
        offer: offer
    }));
}

// MI PRIMAMO POZIV OD STAROG KORISNIKA
async function handleReceiveOffer(senderUsername, offer) {
    console.log(`Primio Offer od: ${senderUsername}`);
    
    // Obavezno osiguraj da mikrofon radi prije odgovora
    if (!localStream) await startVoice();

    const pc = createPeerConnection(senderUsername);
    await pc.setRemoteDescription(new RTCSessionDescription(offer));
    
    const answer = await pc.createAnswer();
    await pc.setLocalDescription(answer);

    console.log(`Šaljem Answer za: ${senderUsername}`);
    ws.send(JSON.stringify({
        type: 'webrtc_answer',
        target: senderUsername,
        answer: answer
    }));
}

// PRIMAMO ODGOVOR NA NAŠ POZIV
async function handleReceiveAnswer(senderUsername, answer) {
    console.log(`Primio Answer od: ${senderUsername}`);
    const pc = peers[senderUsername];
    if (pc) {
        await pc.setRemoteDescription(new RTCSessionDescription(answer));
    }
}

// PRIMAMO ICE PUTANJE
async function handleReceiveIceCandidate(senderUsername, candidate) {
    const pc = peers[senderUsername];
    if (pc) {
        try {
            await pc.addIceCandidate(new RTCIceCandidate(candidate));
        } catch (e) {
            console.error("Greška pri dodavanju ICE kandidata", e);
        }
    }
}

function closePeerConnection(username) {
    if (peers[username]) {
        peers[username].close();
        delete peers[username];
    }
    const audioEl = document.getElementById(`audio-${username}`);
    if (audioEl) audioEl.remove();
}
