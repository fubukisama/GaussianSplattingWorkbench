# SPDX-FileCopyrightText: 2026 Gaussian Scene Workbench Contributors
# SPDX-License-Identifier: MIT
"""Read the allocation behind a tensor view without moving or copying it."""


def backing_storage(tensor):
    """Both storage APIs expose the allocation's base data_ptr() and byte nbytes()."""
    untyped = getattr(tensor, "untyped_storage", None)
    return untyped() if untyped is not None else tensor.storage()
