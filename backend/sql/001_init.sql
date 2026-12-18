create table settings(
    key text primary key,
    value text not null
);

create table import_months(
    username text not null,
    month_url text not null,
    imported_at timestamptz not null default now(),
    primary key(username, month_url)
);

create table repertoires(
    id serial primary key,
    name text not null,
    color char(1) not null check (color in ('w','b'))
);

create table games(
    id bigserial primary key,
    username text not null,
    chesscom_url text not null unique,
    pgn text not null,
    user_color char(1) not null check (user_color in ('w','b')),
    white text not null,
    black text not null,
    white_elo int,
    black_elo int,
    result char(1) not null check (result in ('W','D','L')),
    time_class text,
    end_time timestamptz not null,
    eco text,
    opening_family text,
    opening_variation text,
    book_exit_ply int,
    status text not null default 'pending'
        check (status in ('pending','in_progress','analyzed','failed')),
    attempts int not null default 0,
    repertoire_id int references repertoires(id) on delete set null,
    rep_exit_ply int,
    analyzed_at timestamptz
);
create index games_user_end_idx on games(username, end_time desc);
create index games_status_end_idx on games(status, end_time desc);

-- Evals are centipawns from the MOVER's point of view.
create table moves(
    game_id bigint not null references games(id) on delete cascade,
    ply int not null,
    san text not null,
    uci text not null,
    fen_before text not null,
    eval_before int,
    eval_after int,
    mate_before int,
    mate_after int,
    best_uci text,
    pv text,
    win_drop real,
    grade text check (grade in ('ok','inaccuracy','mistake','blunder')),
    tactic_kind text check (tactic_kind in ('missed','allowed')),
    tactic_motif text,
    tactic_sub text,
    clock_ms int,
    primary key(game_id, ply)
);

create table rep_nodes(
    id bigserial primary key,
    repertoire_id int not null references repertoires(id) on delete cascade,
    parent_id bigint references rep_nodes(id) on delete cascade,
    epd_before text not null,
    san text not null,
    uci text not null,
    fen_after text not null,
    is_user_move boolean not null,
    is_main boolean not null default false,
    comment text
);
create index rep_nodes_rep_epd_idx on rep_nodes(repertoire_id, epd_before);

create table drill_state(
    node_id bigint primary key references rep_nodes(id) on delete cascade,
    box int not null default 0,
    due_at timestamptz not null default now(),
    attempts int not null default 0,
    failures int not null default 0
);

create table puzzle_attempts(
    game_id bigint not null,
    ply int not null,
    attempted_at timestamptz not null default now(),
    solved boolean not null,
    foreign key (game_id, ply) references moves(game_id, ply) on delete cascade
);
create index puzzle_attempts_idx on puzzle_attempts(game_id, ply);
