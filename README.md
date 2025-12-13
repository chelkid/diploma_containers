# Analysis of Container Architecture and Methods of Escape and Security

This repository contains all materials related to the diploma thesis:

**"Analysis of container architecture and methods of escape and security"**

---

This repositori consist of:
* Scripts and graphs used in cgroups experement
* Module used for container escaping in Linux capabilities experement
* Programs used in seccomps in experement
* Implementation of a **minimal container runtime** (`isolate`)

---

## 🛠 Requirements

To run the experiments or build the `isolate` tool, the following are required:

* Linux kernel with support for:
  * namespaces
  * cgroups v2
  * apabilities
  * seccomp-bpf
* GCC
* `make`
* Sudo

Recommended environment:

* Ubuntu / Debian-based distributions

---

## 🚀 Building and Running

Compilation:

```bash
cd isolate
make
```

Before running `isolate` you should create `rootfs` filesystem in which will programs be runned. It can be created automaticly with `prepare.sh`.

Example usage:

```bash
sudo ./isolate sh
```
