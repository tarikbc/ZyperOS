CHECKS += check-image-modules
#@ handhelds
#| every kernel module a handheld's system needs is in its image, for each handheld in
#| `config/handhelds` with an image of its own, and QEMU's: each module a program loads by its name
#| (`tun` for Private Network, `ext4` for a second card, `overlay` for a port's own root,
#| `snd-usb-audio` for USB headphones...) and each `insmod` of a TrimUI's start scripts is built into
#| its kernel or gets into its root, by the settings that kernel is built from (`tools/kernelcfg.sh`),
#| the package that carries the modules and the script that builds them; each `=m` of a TrimUI's kernel,
#| whose root gets only what its package names, is one the package takes; a `modprobe` by a name the
#| check does not know, or an `insmod` it cannot read, fails. The same script looks at a built root as
#| each image is put together (`plastron/buildroot/board/zyperos/post-image-slots.sh`), and there an
#| image is not made with a module missing that its kernel's build made or a package built, one
#| without its line in `modules.dep`, or a kernel of another build than the modules. Here it runs on
#| made-up roots and on copies of the sources, whole and with one of those taken away each, and must
#| fail on each. Host Python

check-image-modules:
	@sh tools/image-modules-check.sh
