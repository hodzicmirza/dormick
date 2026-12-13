#!/bin/bash

# Create the build folder if it does not exist
mkdir -p build

echo "🚀 Building the new C++ WebSocket server..."
g++ server/main_ws.cpp -o build/dormick_ws_server -lpthread
if [ $? -eq 0 ]; then
    echo "✅ WebSocket server built successfully!"
else
    echo "❌ Error building the server!"
    exit 1
fi
