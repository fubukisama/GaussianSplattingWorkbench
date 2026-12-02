# CloudCompare ASCII column adapter

Adapted from CloudCompare v2.13.2, commit `49dbbb662f296c7780aae717897c85b3cb3764ed`:
[AsciiOpenDlg.cpp](https://github.com/CloudCompare/CloudCompare/blob/49dbbb662f296c7780aae717897c85b3cb3764ed/libs/qCC_io/src/AsciiOpenDlg.cpp)
(blob `f3836aebd1ebe2ae4e8b974a259a065f3f84b817`) and
[AsciiFilter.cpp](https://github.com/CloudCompare/CloudCompare/blob/49dbbb662f296c7780aae717897c85b3cb3764ed/libs/qCC_io/src/AsciiFilter.cpp)
(blob `0965af81997ab5a76dccf61d34c004b081459564`).
Copyright EDF R&D / TELECOM ParisTech (ENST-TSI), GPL-2.0-or-later; distributed
with the GPL-3.0-or-later desktop and its COPYING. AsciiColumns.h adapts the
header-role recognition, best-separator search and whitespace tokenization.
Workbench retains empty delimited fields, recognizes escaped CSV quotes, and
checks numeric values rather than letting an invalid coordinate turn into zero.
No CloudCompare executable or plugin is required.
