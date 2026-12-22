-- One row per first-try training move, for "last N moves" accuracy stats.
create table training_moves(
    id bigserial primary key,
    source text not null check (source in ('puzzle','drill','mistakes')),
    correct boolean not null,
    at timestamptz not null default now(),
    repertoire_id int references repertoires(id) on delete set null,
    group_key text  -- puzzle: tactic motif; drill/mistakes: opening line label
);
create index training_moves_source_idx on training_moves(source, id desc);
