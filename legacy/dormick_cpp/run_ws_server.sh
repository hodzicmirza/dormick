#!/bin/bash

if [ ! -f "build/dormick_ws_server" ]; then
    echo "❌ The server is not built! Run the script first: ./build_ws.sh"
    exit 1
fi

# Kill Node.js in case it happens to run on port 3000
fuser -k 3000/tcp 2>/dev/null

echo "💻 Starting the C++ WebSocket server on port 3000..."
./build/dormick_ws_server
