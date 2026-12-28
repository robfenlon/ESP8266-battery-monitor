create table if not exists public.battery_voltage_snapshots (
    device_id uuid not null references public.battery_devices(id) on delete cascade,
    sampled_at timestamptz not null,
    observed_at timestamptz not null,
    selected_battery_index smallint not null check (selected_battery_index between 0 and 7),
    voltage_1 numeric(6,3) check (voltage_1 between 2 and 20),
    voltage_2 numeric(6,3) check (voltage_2 between 2 and 20),
    voltage_3 numeric(6,3) check (voltage_3 between 2 and 20),
    voltage_4 numeric(6,3) check (voltage_4 between 2 and 20),
    voltage_5 numeric(6,3) check (voltage_5 between 2 and 20),
    voltage_6 numeric(6,3) check (voltage_6 between 2 and 20),
    voltage_7 numeric(6,3) check (voltage_7 between 2 and 20),
    received_at timestamptz not null default now(),
    primary key (device_id, sampled_at),
    check (voltage_1 is not null or voltage_2 is not null or voltage_3 is not null or
           voltage_4 is not null or voltage_5 is not null or voltage_6 is not null or
           voltage_7 is not null)
);

create index if not exists battery_voltage_snapshots_sampled_at_idx
    on public.battery_voltage_snapshots (sampled_at);

alter table public.battery_voltage_snapshots enable row level security;
revoke all on public.battery_voltage_snapshots from anon, authenticated;
grant select on public.battery_voltage_snapshots to authenticated;

create policy "users read permitted voltage snapshots"
    on public.battery_voltage_snapshots for select to authenticated
    using (exists (
        select 1 from public.battery_device_access access
        where access.device_id = battery_voltage_snapshots.device_id
          and access.user_id = (select auth.uid())
    ));

do $$
declare
    existing_job_id bigint;
begin
    select jobid into existing_job_id
    from cron.job
    where jobname = 'prune-battery-voltage-snapshots';

    if existing_job_id is not null then
        perform cron.unschedule(existing_job_id);
    end if;

    perform cron.schedule(
        'prune-battery-voltage-snapshots',
        '*/15 * * * *',
        $job$
            delete from public.battery_voltage_snapshots
            where sampled_at < now() - interval '30 days';
        $job$
    );
end;
$$;
