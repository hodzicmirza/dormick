const express = require('express');
const http = require('http');
const WebSocket = require('ws');
const path = require('path');

const app = express();
const server = http.createServer(app);
const wss = new WebSocket.Server({ server });

// Serve static files (frontend)
app.use(express.static(path.join(__dirname, 'public')));

// Stanje aplikacije
const clients = new Map(); // ws -> { username, channelId }
const channels = {
    1: { id: 1, name: "Glavni Kanal", users: new Set() },
    2: { id: 2, name: "Igrice", users: new Set() }
};

wss.on('connection', (ws) => {
    console.log('Novi WebSocket klijent spojen');
    
    // Inicijalno stanje klijenta
    clients.set(ws, { username: null, channelId: null });

    // Slanje liste kanala klijentu odmah
    const channelList = Object.values(channels).map(c => ({ id: c.id, name: c.name, users: Array.from(c.users).map(clientWs => clients.get(clientWs).username) }));
    ws.send(JSON.stringify({ type: 'channel_list', channels: channelList }));

    ws.on('message', (messageAsString) => {
        let msg;
        try {
            msg = JSON.parse(messageAsString);
        } catch (e) {
            return;
        }

        const clientData = clients.get(ws);

        if (msg.type === 'login') {
            clientData.username = msg.username;
            ws.send(JSON.stringify({ type: 'login_success', username: msg.username }));
            broadcastChannelList();
        } 
        else if (msg.type === 'join_channel') {
            // Ako je bio u starom kanalu, izbaci ga
            if (clientData.channelId && channels[clientData.channelId]) {
                channels[clientData.channelId].users.delete(ws);
            }
            
            clientData.channelId = msg.channelId;
            if (channels[msg.channelId]) {
                channels[msg.channelId].users.add(ws);
                
                ws.send(JSON.stringify({ type: 'joined_channel', channelId: msg.channelId, channelName: channels[msg.channelId].name }));
                broadcastChannelList();

                // Obavijesti ostale u kanalu da se neko spojio (kako bi mu poslali WebRTC Offer)
                broadcastToChannel(msg.channelId, {
                    type: 'user_joined',
                    username: clientData.username
                }, ws); // Ne šalji samom sebi
            }
        }
        else if (msg.type === 'chat_message') {
            if (clientData.channelId) {
                broadcastToChannel(clientData.channelId, {
                    type: 'chat_message',
                    username: clientData.username,
                    text: msg.text,
                    time: new Date().toLocaleTimeString()
                });
            }
        }
        // --- WEBRTC SIGNALING ---
        else if (msg.type === 'webrtc_offer' || msg.type === 'webrtc_answer' || msg.type === 'ice_candidate') {
            // Preusmjeri signal tačno određenom korisniku u kanalu
            const targetUsername = msg.target;
            
            let targetWs = null;
            for (let [otherWs, otherData] of clients.entries()) {
                if (otherData.username === targetUsername && otherData.channelId === clientData.channelId) {
                    targetWs = otherWs;
                    break;
                }
            }

            if (targetWs) {
                msg.sender = clientData.username; // Dodajemo informaciju ko šalje
                targetWs.send(JSON.stringify(msg));
            }
        }
    });

    ws.on('close', () => {
        const clientData = clients.get(ws);
        if (clientData.channelId && channels[clientData.channelId]) {
            channels[clientData.channelId].users.delete(ws);
            broadcastToChannel(clientData.channelId, { type: 'user_left', username: clientData.username });
        }
        clients.delete(ws);
        broadcastChannelList();
        console.log('Klijent odspojen');
    });
});

function broadcastChannelList() {
    const channelList = Object.values(channels).map(c => ({ id: c.id, name: c.name, users: Array.from(c.users).map(clientWs => clients.get(clientWs).username) }));
    const msg = JSON.stringify({ type: 'channel_list', channels: channelList });
    for (let ws of clients.keys()) {
        if (ws.readyState === WebSocket.OPEN) {
            ws.send(msg);
        }
    }
}

function broadcastToChannel(channelId, msgObj, excludeWs = null) {
    const channel = channels[channelId];
    if (!channel) return;
    
    const msgStr = JSON.stringify(msgObj);
    for (let ws of channel.users) {
        if (ws !== excludeWs && ws.readyState === WebSocket.OPEN) {
            ws.send(msgStr);
        }
    }
}

const PORT = process.env.PORT || 3000;
server.listen(PORT, () => {
    console.log(`Dormick Signaling Server radi na http://localhost:${PORT}`);
});
