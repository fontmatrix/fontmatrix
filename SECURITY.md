# Security policy

## Supported versions

Fixes go into the `master` branch and the next release. Only the latest
release is supported; there are no maintenance branches for older ones.

## Reporting a vulnerability

Please do not open a public issue for a security problem. Report it in
private instead:

<https://github.com/fontmatrix/fontmatrix/security/advisories/new>

(*Security → Report a vulnerability* on the project page.) The report is
visible only to the maintainers until an advisory is published.

It helps to have:

- the version of Fontmatrix and where it came from (Flatpak, AppImage,
  Windows installer, distribution package, own build);
- what has to happen for the problem to show, with the file that
  triggers it if there is one;
- what an attacker gains.

You will get an answer in the report itself. When the problem is
confirmed, the fix and the advisory are published together, and the
advisory names you unless you ask otherwise.

## What is of particular interest

- the helper that activates fonts for all users (`src/helper/`): it runs
  as root, through polkit;
- files Fontmatrix opens that it did not make: fonts, PDFs (*Tools →
  Extract fonts*), the catalogue and the files of a remote directory;
- what the Flatpak can reach outside its sandbox.

A crash or a wrong result in FreeType, HarfBuzz, PoDoFo, Qt or KDE
Frameworks that needs no Fontmatrix code to reproduce belongs to that
project. If you are not sure whose it is, report it here.
