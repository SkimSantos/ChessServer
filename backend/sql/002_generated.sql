-- Repertoires built by "generate from my games"; regeneration replaces only these.
alter table repertoires add column generated boolean not null default false;
