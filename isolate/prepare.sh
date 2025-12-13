#!/bin/bash

wget https://dl-cdn.alpinelinux.org/alpine/v3.23/releases/x86_64/alpine-minirootfs-3.23.0-x86_64.tar.gz
mkdir -p rootfs && tar -xzf alpine-minirootfs-*-x86_64.tar.gz -C rootfs
