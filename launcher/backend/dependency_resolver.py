from __future__ import annotations

from dataclasses import dataclass, field

from packaging.version import Version

from .errors import ValidationError
from .mod_validator import parse_dependency
from .models import ModMetadata


@dataclass
class ResolutionPlan:
    enable: set[str] = field(default_factory=set)
    disable: set[str] = field(default_factory=set)
    missing: list[str] = field(default_factory=list)

    @property
    def valid(self) -> bool:
        return not self.missing


class DependencyResolver:
    def __init__(self, mods: dict[str, ModMetadata]):
        self.mods = mods

    def plan_enable(self, mod_id: str, enabled: set[str]) -> ResolutionPlan:
        if mod_id not in self.mods:
            raise ValidationError(f"Mod is not installed: {mod_id}")
        plan = ResolutionPlan()
        visiting: set[str] = set()

        def visit(current: str) -> None:
            if current in visiting:
                raise ValidationError(f"Circular dependency detected at {current}.")
            if current in plan.enable or current in enabled:
                return
            visiting.add(current)
            metadata = self.mods[current]
            for expression in metadata.dependencies:
                dep_id, constraint = parse_dependency(expression)
                dependency = self.mods.get(dep_id)
                if dependency is None or Version(dependency.version) not in constraint:
                    plan.missing.append(expression)
                else:
                    visit(dep_id)
            visiting.remove(current)
            plan.enable.add(current)
            for conflict in metadata.conflicts:
                conflict_id, _ = parse_dependency(conflict)
                if conflict_id in enabled or conflict_id in plan.enable:
                    plan.disable.add(conflict_id)

        visit(mod_id)
        plan.enable -= plan.disable
        return plan

    def plan_disable(self, mod_id: str, enabled: set[str]) -> ResolutionPlan:
        plan = ResolutionPlan(disable={mod_id})
        changed = True
        while changed:
            changed = False
            for candidate in enabled - plan.disable:
                deps = {parse_dependency(v)[0] for v in self.mods[candidate].dependencies}
                if deps & plan.disable:
                    plan.disable.add(candidate)
                    changed = True
        return plan

