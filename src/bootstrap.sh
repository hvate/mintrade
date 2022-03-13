#!/bin/sh

#best use a temporary fold to setup the whole develop enviroment.

apt-get install libssl1.0.0 libssl-dev -y
apt-get install libcurl4-openssl-dev -y
ln -s /lib/x86_64-linux-gnu/libssl.so.1.0.0 /lib/x86_64-linux-gnu/libssl.so.10
ln -s /lib/x86_64-linux-gnu/libcrypto.so.1.0.0 /lib/x86_64-linux-gnu/libcrypto.so.10

apt-get install libboost-all-dev -y
apt-get install libprotobuf-dev protobuf-compiler -y
apt-get install librabbitmq-dev -y
apt-get install libjsoncpp-dev -y

apt-get install libpgm-5.2-0 -y
apt-get install libpgm-dev -y
apt-get install libffi-dev -y

apt-get install libtool pkg-config build-essential autoconf automake -y
apt-get install uuid-dev -y
#apt-get install catch -y
apt-get install libspdlog-dev -y
#apt-get install libtinyxml-dev -y

wget https://github.com/zeromq/zeromq4-1/releases/download/v4.1.6/zeromq-4.1.6.tar.gz
tar -xvf zeromq-4.1.6.tar.gz
cd zeromq-4.1.6
./configure --with-pgm
make install
ldconfig
