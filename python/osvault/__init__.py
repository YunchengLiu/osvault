"""Store small binary values in the current user's native protected storage."""

from ._osvault import clear, enumerate, vault

__all__ = ["clear", "enumerate", "vault"]
