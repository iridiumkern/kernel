# Iridium

If it works it works!

## What is Iridium

Iridium is my hobbyist kernel. It is a WIP system. More to come in this readme as time goes!

## Stance on AI

AI was used in early development of the kernel, AI is no longer used, and all of its code as of now, is no longer in the kernel!

## The CSPRNG

I consider it a CSPRNG as it has no obvious issues, relies on a cryptographic primitive (for all inputs and output) that has been proven (SHA-512), and passes all but two NIST tests (check the outputs in finalNISTReport.txt), though this test was on the more limited side (out of the nist.bin file I only tested 5,000,000 bits of the 83,886,080 bits).