// Global variables
let ws;
let myUsername = null;
let currentChannelId = null;
let localStream = null;
const peers = {}; // username -> RTCPeerConnection

// DOM elements
const loginScreen = document.getElementById('login-screen');
const appScreen = document.getElementById('app-screen');
const channelListEl = document.getElementById('channelListEl');
const chatArea = document.getElementById('chatArea');
const chatInput = document.getElementById('chatInput');
const sendBtn = document.getElementById('sendBtn');
const voiceControls = document.getElementById('voiceControls');
const audioContainer = document.getElementById('audio-container');

// WebRTC configuration
const rtcConfig = {
    iceServers: [
        { urls: 'stun:stun.l.google.com:19302' },
        { urls: 'stun:stun1.l.google.com:19302' }
    ]
};

// 1. Connecting to the WebSocket server
function connectWebSocket() {
    const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
    ws = new WebSocket(`${protocol}//${window.location.host}`);

    ws.onopen = () => console.log('Connected to the signaling server');
    
    ws.onmessage = async (event) => {
        const msg = JSON.parse(event.data);
        await handleServerMessage(msg);
    };

    ws.onclose = () => {
        alert("Connection to the server lost!");
        window.location.reload();
    };
}

// 2. Handling messages from the server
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
            appendSystemMessage(`You joined the channel: ${msg.channelName}`);
            
            // Start your microphone AS SOON AS YOU JOIN THE CHANNEL
            await startVoice();
            break;

        case 'chat_message':
            appendMessage(msg.username, msg.time, msg.text);
            break;

        case 'user_joined':
            appendSystemMessage(`${msg.username} joined the channel.`);
            // Wait a little for the new user to get their microphone, then we call them
            setTimeout(() => {
                if (localStream) {
                    initiateCall(msg.username);
                }
            }, 1000);
            break;

        case 'user_left':
            appendSystemMessage(`${msg.username} left the channel.`);
            closePeerConnection(msg.username);
            break;

        // --- WebRTC signaling messages ---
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

// 3. UI actions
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
    
    // Close all old WebRTC connections if we switch channels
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
    appendSystemMessage("Voice call ended.");
    
    // Leave the channel on the server
    currentChannelId = null;
    document.getElementById('currentChannelName').innerText = "Pick a channel";
}

// 4. Showing UI elements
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
// WebRTC LOGIC - FULL MESH NETWORK
// ==========================================

async function startVoice() {
    try {
        if (!localStream) {
            localStream = await navigator.mediaDevices.getUserMedia({ audio: true, video: false });
            voiceControls.classList.add('active');
            console.log("Microphone on.");
        }
    } catch (e) {
        alert("Cannot access the microphone! Check the browser permissions.");
        console.error(e);
    }
}

function createPeerConnection(targetUsername) {
    const pc = new RTCPeerConnection(rtcConfig);

    // 1. Add our microphone (localStream) so the other side hears it
    if (localStream) {
        localStream.getTracks().forEach(track => {
            pc.addTrack(track, localStream);
        });
    }

    // 2. When we find a network path, send it over the WebSocket
    pc.onicecandidate = (event) => {
        if (event.candidate) {
            ws.send(JSON.stringify({
                type: 'ice_candidate',
                target: targetUsername,
                candidate: event.candidate
            }));
        }
    };

    // 3. When we receive someone else's audio, we play it
    pc.ontrack = (event) => {
        console.log(`Got an audio track from: ${targetUsername}`);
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

// WE CALL THE NEW USER
async function initiateCall(targetUsername) {
    console.log(`Creating an Offer for: ${targetUsername}`);
    const pc = createPeerConnection(targetUsername);
    
    const offer = await pc.createOffer();
    await pc.setLocalDescription(offer);

    ws.send(JSON.stringify({
        type: 'webrtc_offer',
        target: targetUsername,
        offer: offer
    }));
}

// WE RECEIVE A CALL FROM AN EXISTING USER
async function handleReceiveOffer(senderUsername, offer) {
    console.log(`Received an Offer from: ${senderUsername}`);
    
    // Make sure the microphone works before answering
    if (!localStream) await startVoice();

    const pc = createPeerConnection(senderUsername);
    await pc.setRemoteDescription(new RTCSessionDescription(offer));
    
    const answer = await pc.createAnswer();
    await pc.setLocalDescription(answer);

    console.log(`Sending an Answer to: ${senderUsername}`);
    ws.send(JSON.stringify({
        type: 'webrtc_answer',
        target: senderUsername,
        answer: answer
    }));
}

// WE RECEIVE THE ANSWER TO OUR CALL
async function handleReceiveAnswer(senderUsername, answer) {
    console.log(`Received an Answer from: ${senderUsername}`);
    const pc = peers[senderUsername];
    if (pc) {
        await pc.setRemoteDescription(new RTCSessionDescription(answer));
    }
}

// WE RECEIVE ICE PATHS
async function handleReceiveIceCandidate(senderUsername, candidate) {
    const pc = peers[senderUsername];
    if (pc) {
        try {
            await pc.addIceCandidate(new RTCIceCandidate(candidate));
        } catch (e) {
            console.error("Error adding an ICE candidate", e);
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
