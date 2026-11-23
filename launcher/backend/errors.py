class LauncherError(Exception):
    """Expected, user-presentable launcher error."""


class ValidationError(LauncherError):
    pass


class ConfirmationRequired(LauncherError):
    pass

