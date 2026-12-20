-- Mistakes-drill progress per (repertoire, position, answer). An item is listed while its
-- current error count exceeds cleared_count.
create table mistake_progress(
    repertoire_id int not null references repertoires(id) on delete cascade,
    epd text not null,
    answer_uci text not null,
    streak int not null default 0,
    cleared_count int not null default 0,
    primary key(repertoire_id, epd, answer_uci)
);
