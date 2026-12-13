#!/bin/bash

# Check whether the client is built
if [ ! -f "build/dormick_client" ]; then
    echo "The client is not built! Run the script first: ./build.sh"
    exit 1
fi

echo "Starting the Dormick client..."
./build/dormick_client
