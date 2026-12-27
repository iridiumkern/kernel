Iridium is a small and simple hobbyist Operating System designed to be functional, secure, and fast (without giving up design goals or security). It is primarily written in C11 and C++11. With all features Iridium has a very simple style of how it works.

C++ should be written like C, but with namespaces and autos. It should look like C, and if you removed the namespaces it should compile as C (excluding the autos of course).

# How code should look

Here is how code should look (just a quick example).

```
if (shouldcrash) {
	#ifdef __x86_64__
	__asm("ud2");
	#else
	kpanic("Kernel told to crash!");
	#endif
}
```

Code should NOT look like this or any other odd format.
```
if (shouldcrash)
{
#ifdef __x86_64__
	__asm("ud2");
#else
	kpanic("Kernel told to crash!");
#endif
}
```

Functions should be ideally one or two words, if two it should be for example SetMADTptr if in C, with an `_` allowed. If you are using C++, the above name would be under a namespace.