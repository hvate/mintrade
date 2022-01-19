# 安装

目前 ploutus 依赖不多，仅依赖 boost 和 protobuf，目前运行环境为 Ubuntu16.04lts，其他版本可能会遇到问题。
* gcc version 5.3.1
* libboost1.58-dev
* libprotoc 2.6.1
* zeromq

## 安装 pip

如果需要安装 pip2，找到一台已经安装 pip2 的机器（如 192.168.1.31），将以下文件或文件夹拷贝到新机器上（路径一致）：
* /usr/local/lib/python2.7/dist-packages/pip
* /usr/local/bin/pip
* /usr/local/bin/pip2
* /usr/local/bin/pip2.7

## 编译安装 ploutus

用 root 权限执行以下命令：
1. apt-get install rpm
2. apt-get install python-pip
3. 进入 ploutus/ploutus 目录，执行 sh bootstrap.sh
4. 进入 ploutus/ploutus 目录，执行 make clean && make installers
   > 在此过程中如果报错找不到某 so 文件或 lib，就去 ploutus/ploutus 目录下对应名称的目录中执行 make
5. 进入 build/release 目录, 执行 python setup.py install --force
6. pip install --upgrade pip
7. apt-get install python-protobuf
8. pip install pyzmq
9. apt-get install python-tables
