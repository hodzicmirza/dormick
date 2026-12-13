#!/bin/bash

# Provjera da li je server preveden
if [ ! -f "build/dormick_server" ]; then
    echo "Server nije preveden! Pokrenite prvo skriptu: ./build.sh"
    exit 1
fi

echo "Pokrećem Dormick Server..."
./build/dormick_server
