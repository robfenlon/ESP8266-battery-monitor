alter table public.battery_voltage_snapshots
    add column if not exists actively_charging_battery_index smallint not null default 0
    check (actively_charging_battery_index between 0 and 7);
