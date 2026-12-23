"""Resolve recorded co-op names without renaming evidence or changing manifest keys."""

CURRENT = "NoReturnCoop"
LEGACY = "NoReturnStandalone"


def names(name):
    """Current first, then the pre-rename spelling of this same file."""
    return name, name.replace(CURRENT + ".", LEGACY + ".", 1)


def recorded(path):
    if path.is_file():
        return path
    previous = path.with_name(names(path.name)[1])
    return previous if previous.is_file() else path


def recordings(folder, pattern, recursive=False):
    find = folder.rglob if recursive else folder.glob
    for spelling in names(pattern):
        yield from find(spelling)


def companion(status, name):
    """Pair movement with the selected status, even in a mixed folder."""
    return names(name)[int(bool(status and status.startswith(LEGACY + ".")))]
