#!/bin/bash

# Check whether the server is built
if [ ! -f "build/dormick_server" ]; then
    echo "The server is not built! Run the script first: ./build.sh"
    exit 1
fi

echo "Starting the Dormick server..."
./build/dormick_server
