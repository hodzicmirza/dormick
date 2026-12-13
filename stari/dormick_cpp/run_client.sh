#!/bin/bash

# Provjera da li je klijent preveden
if [ ! -f "build/dormick_client" ]; then
    echo "Klijent nije preveden! Pokrenite prvo skriptu: ./build.sh"
    exit 1
fi

echo "Pokrećem Dormick Klijent..."
./build/dormick_client
