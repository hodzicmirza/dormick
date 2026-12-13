#!/bin/bash

# Pravimo build folder ako ne postoji
mkdir -p build

echo "Prevodim Dormick Server..."
g++ server/main.cpp server/serverMain.cpp -o build/dormick_server
if [ $? -eq 0 ]; then
    echo "Server uspješno preveden!"
else
    echo "Greška pri prevođenju servera!"
    exit 1
fi

echo "Prevodim Dormick Klijent..."
g++ client/mainOdKlijenta.cpp client/klijentMain.cpp -o build/dormick_client -lportaudio
if [ $? -eq 0 ]; then
    echo "Klijent uspješno preveden!"
else
    echo "Greška pri prevođenju klijenta!"
    exit 1
fi

echo "Svi programi su uspješno prevedeni. Izvršne datoteke se nalaze u 'build' folderu."
