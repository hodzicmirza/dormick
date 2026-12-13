#!/bin/bash

# Create the build folder if it does not exist
mkdir -p build

echo "Building the Dormick server..."
g++ server/main.cpp server/serverMain.cpp -o build/dormick_server
if [ $? -eq 0 ]; then
    echo "Server built successfully!"
else
    echo "Error building the server!"
    exit 1
fi

echo "Building the Dormick client..."
g++ client/main.cpp client/client.cpp -o build/dormick_client -lportaudio
if [ $? -eq 0 ]; then
    echo "Client built successfully!"
else
    echo "Error building the client!"
    exit 1
fi

echo "All programs built successfully. The executables are in the 'build' folder."
