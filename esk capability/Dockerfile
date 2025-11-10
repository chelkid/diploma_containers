FROM debian:12

RUN apt-get update 
RUN apt-get install -y \
    build-essential \
    kmod

WORKDIR /test
COPY escape_module.ko

CMD ["/bin/bash", "-c", "echo 'Research environment ready'; /bin/bash"]