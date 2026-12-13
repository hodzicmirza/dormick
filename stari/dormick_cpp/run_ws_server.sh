#!/bin/bash

if [ ! -f "build/dormick_ws_server" ]; then
    echo "❌ Server nije preveden! Pokrenite prvo skriptu: ./build_ws.sh"
    exit 1
fi

# Ubijamo Node.js ako slučajno radi na portu 3000
fuser -k 3000/tcp 2>/dev/null

echo "💻 Pokrećem C++ WebSocket Server na portu 3000..."
./build/dormick_ws_server
