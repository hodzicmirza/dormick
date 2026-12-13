#!/bin/bash

# Pravimo build folder ako ne postoji
mkdir -p build

echo "🚀 Prevodim Novi C++ WebSocket Server..."
g++ server/main_ws.cpp -o build/dormick_ws_server -lpthread
if [ $? -eq 0 ]; then
    echo "✅ WebSocket Server uspješno preveden!"
else
    echo "❌ Greška pri prevođenju servera!"
    exit 1
fi
