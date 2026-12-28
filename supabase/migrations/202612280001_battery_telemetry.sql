create table if not exists public.battery_devices (
    id uuid primary key,
    name text not null,
    device_token_sha256 text not null check (device_token_sha256 ~ '^[0-9a-f]{64}$'),
    created_at timestamptz not null default now()
);

create table if not exists public.battery_device_access (
    device_id uuid not null references public.battery_devices(id) on delete cascade,
    user_id uuid not null references auth.users(id) on delete cascade,
    created_at timestamptz not null default now(),
    primary key (device_id, user_id)
);

create table if not exists public.battery_voltage_samples (
    device_id uuid not null references public.battery_devices(id) on delete cascade,
    battery_index smallint not null check (battery_index between 1 and 7),
    sampled_at timestamptz not null,
    voltage numeric(6,3) not null check (voltage between 2 and 20),
    received_at timestamptz not null default now(),
    primary key (device_id, battery_index, sampled_at)
);

create index if not exists battery_voltage_samples_time_idx
    on public.battery_voltage_samples (device_id, sampled_at desc);

create table if not exists public.battery_device_status (
    device_id uuid primary key references public.battery_devices(id) on delete cascade,
    selected_battery_index smallint not null check (selected_battery_index between 0 and 7),
    observed_at timestamptz not null,
    received_at timestamptz not null default now()
);

alter table public.battery_devices enable row level security;
alter table public.battery_device_access enable row level security;
alter table public.battery_voltage_samples enable row level security;
alter table public.battery_device_status enable row level security;

-- Authenticated users can see only devices explicitly granted to their account.
create policy "users read their device grants"
    on public.battery_device_access for select to authenticated
    using (user_id = (select auth.uid()));

create policy "users read permitted voltage samples"
    on public.battery_voltage_samples for select to authenticated
    using (exists (
        select 1 from public.battery_device_access access
        where access.device_id = battery_voltage_samples.device_id
          and access.user_id = (select auth.uid())
    ));

create policy "users read permitted device status"
    on public.battery_device_status for select to authenticated
    using (exists (
        select 1 from public.battery_device_access access
        where access.device_id = battery_device_status.device_id
          and access.user_id = (select auth.uid())
    ));

-- No client-facing policies are defined for battery_devices, so token hashes stay private.
revoke all on public.battery_devices from anon, authenticated;
revoke all on public.battery_device_access from anon, authenticated;
revoke all on public.battery_voltage_samples from anon, authenticated;
revoke all on public.battery_device_status from anon, authenticated;
grant select on public.battery_device_access to authenticated;
grant select on public.battery_voltage_samples to authenticated;
grant select on public.battery_device_status to authenticated;
