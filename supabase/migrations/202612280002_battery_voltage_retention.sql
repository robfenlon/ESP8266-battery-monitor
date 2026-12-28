-- Keep only the most recent 30 days of voltage history.
-- The time-only index makes global expiry cleanup efficient.
create index if not exists battery_voltage_samples_sampled_at_idx
    on public.battery_voltage_samples (sampled_at);

create extension if not exists pg_cron;

do $$
declare
    existing_job_id bigint;
begin
    select jobid into existing_job_id
    from cron.job
    where jobname = 'prune-battery-voltage-samples';

    if existing_job_id is not null then
        perform cron.unschedule(existing_job_id);
    end if;

    perform cron.schedule(
        'prune-battery-voltage-samples',
        '*/15 * * * *',
        $job$
            delete from public.battery_voltage_samples
            where sampled_at < now() - interval '30 days';
        $job$
    );
end;
$$;
