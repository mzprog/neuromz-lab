# NeuroMZ Lab

**The desktop program of [NeuroMZ](https://github.com/mzprog/neuromz)**, in C: what the `neuromz` command-line
program does, in a window. Its interface is built on the Nodis library.

This is 2.0.0 in development (branch `2.0.0-dev`). It has its Home, Projects, Models, Train, Jobs, Run and Settings
pages. The top of a page, with its title and buttons, stays while the part under its line scrolls.

A button or a field shows only when your role lets you do what it is for, by the server's own rules. What a server does
not tell beforehand, as whether a login of its tokens file may create a project, it decides when it is asked, and Lab
shows its answer.

## The connection

Lab reads the same file as `neuromz`, `~/.config/neuromz/client.conf` or the one that `NEUROMZ_CLIENT_CONFIG` names,
with the same meaning: it reads it, and talks to the server, through NeuroMZ's command layer (neuromz-client), so it
decides as `neuromz` does. What is wrong with the file it says in plain words, without the
path and the number of the line that `neuromz` gives. A server's answer is waited for 10 s, or as long as the profile's
`reply_timeout_ms` says. What a server answers shows exactly as it wrote it. Lab opens the
default profile: a server, or this computer (`mode = local`, or no default profile). It checks the connection every 30 s, and tries again as often when it is lost.
A server locks out who fails too often. So a token or a password that it refused Lab does not try again by itself, until
Lab closes, also not after another profile was used meanwhile: only when another one is saved in Settings or typed, or
with "Retry now". Nor does it go on by itself when the server has locked the login out for a while, or takes none that
the profile has. The status bar's tooltip says how long ago it was checked, and under that what went wrong. While a
change waits for the server (a delete, an upload, a list that loads), the status bar says what it is doing, with a
spinner, from the moment it is confirmed until it ends; a table's selection bar has one too while its rows are changed.
When a file dialog or the clipboard fails, Lab says so in its own words.

"Switch profile" in the avatar's menu lists the profiles of the file, in its order. Choosing one leaves the current
profile, whatever it is doing, and connects as at the start (unless the Settings form has changes: see Settings). It holds until Lab closes: the file's default stays.

A profile with `user =` gets its password from its key `password`, or else as with `neuromz`: from `password_command`,
`password_env` or the variable `NEUROMZ_PASSWORD`. When there is none, Lab asks for it, and asks again when the server
refuses it. The password is kept until Lab closes. With "Save password" it goes into the file, as readable text, once
the server has taken it. `neuromz` takes a saved password too (from NeuroMZ 2.3.0); its `--user` and `--token` come
before it.

Some numbers are Lab's own settings: a line `KEY = N` at the top of `client.conf`, before any profile, gives another
whole number, 1 or more (`neuromz` passes over them; the last line counts; without one, or with another value, the
number below holds). `check_interval_ms` (30000) is how often the connection is checked; `job_interval_ms` (5000) how
often the jobs that run are looked at while a page shows them (every second, or more often, for the one job or plan
that is open); `job_output_bytes` (262144) how much of a prediction's rows a job's page shows (all of them can be saved);
`local_log_bytes` (4000) how much of its log a training on this computer keeps, its newest lines; and `most_results`
(40) how many runs the Run page of a model keeps, the oldest going first; `build_top` (10) how many candidates the
Build tab of a text model lists at first; `explore_memory_kb` (65536, 64 MiB) how much of a model's weights and
values the Network tab holds at once. `check_memory_mb` and `check_short_memory_mb`
are under New model. Lab reads the first two when it starts, the others each time it uses them.

## Settings

"Settings" in the avatar's menu lists the profiles, with a form for the one chosen: its name, this computer or a server,
the host and the port, and the token, or the user and the password. It takes what `neuromz` takes: any name that the
file can hold, and `HOST` or `HOST:PORT`. "Test connection" tries what is in the form, without saving it. "Add profile",
there or in the avatar's menu, begins a new one, ready to type its name. When something in the form is not saved, Lab
asks before another profile takes its place. Switching profile in the avatar's menu or on Home asks too: "Save" saves
the form and then switches, "Discard" forgets the changes and switches, and "Go back" stays with them.

"Save" reads the file again and changes in it only the values that were changed in the form. Comments, the order, all
other keys and what others changed meanwhile stay, and so do the file's permissions. When the current profile was
edited, Lab connects again. A value that the file cannot hold is refused: one with ` #` in it, or with a space at an
end. Another name goes also into `default =`, and into `client.state`, where `neuromz project use` remembers a project
for the profile. The window does not wait for the disk: the page says "Saving…" until the files are written, and Lab
closes only after that.

When a line of the file has a mistake that keeps the chosen profile from being used, that line shows in place of the
form. It is hidden, since it may have a token in it. "Save" puts the corrected line in its place, if nothing is wrong
with it any more; "Take it out" removes it. Then the next such line shows, or the form.

"Delete" asks, then takes the profile out of both files, and `default =` too if it names that profile. Comments above a
profile stay. The profile `local` cannot be deleted: `neuromz` always has it. After that, Lab does what `neuromz` does
without the profile. When it was the default one, that is this computer. When it was the current one, but only chosen in
"Switch profile", as with `--profile NAME`, there is no such profile, and Lab says so until another is chosen.

## Home

What `neuromz show server`, `show storage`, `project list` and `show device` say, asked again with every check and by
"Refresh": the server, the user, the limits in force, the devices, and the projects with what is stored. While a job
of the user runs in the current project, its progress is at the top, with the figures of `neuromz jobs wait MODEL`,
asked every 5 s. With several, it is the one that started first. "Open monitor" shows its whole plan on the Jobs page.

"New project" creates one. While the name is typed, the dialog says what is wrong with it, by the protocol's rule:
`A-Z a-z 0-9 . _ -`, a letter or a digit first, no dot at the end, and no name that Windows keeps for a device. Lab
has no bound of its own on its length, nor on a model's, a dataset's or a version's: the server refuses a name longer
than its file system takes, and a server before NeuroMZ 2.3 one of more than 64 characters, in its own words. The
dialog closes when the project is in the list. The current project stays, as with `neuromz project
create`. An admin of the server can name another owner there, as with `--owner`. A server with `[auth] mode = both`
lets a token of its tokens file create a project, but then does not show it to that login, neither here nor in
`neuromz project list`: the dialog says so, and stays open.

A click on a project opens it on the Projects page.

Without a connection it shows why: the server cannot be reached, it refused the login, the saved password is wrong, or
the settings have a problem. "Retry now" starts over, from the configuration file. When the profile may be what is
wrong, "Open Settings" goes to it, and to the password or the line to correct. For a profile of this
computer it shows only the devices. The server's port shows only in the form of the Settings page.

## Projects

The projects of `neuromz project list` in a table as the others: its owner, your role and what is stored in each, the
current one and your default one marked. It sorts, searches and has pages of 50 like the others, and its checkboxes
select projects to delete together. Tab goes from one to the next, and Enter or Space opens it: `project show`, `models list`, `datasets list`, `jobs list` and `settings
show`, all of that project. It is read when it is opened, and again with every check. Times are in UTC, as `neuromz`
writes them.

At the top of a project's page is what it is and what can be done with it, then its members (the first eight, and a
button for the rest). Under them are three tabs, "Models", "Datasets" and "Jobs", each with a table. A click on a
column's title sorts by it, and another click turns the order around. With the keyboard, Tab goes to the titles and then
to the rows: Left and Right go from title to title, and Enter or Space sorts. The search field keeps the rows that have
the text in one of their cells, and the sort stays when the project, or another one, is opened again. A page of a table
has 50 rows. The saved versions of a model are under it: a click on
"117 versions" shows or hides them. While the window is narrow, the less important columns hide. The edge of a column
can be dragged, and it keeps that width until Lab closes. The limits are at the end, in a section that opens with a
click.

A click on the name in a row opens it, and so does a double click on the row, or Enter in the table. A model opens on
the Models page, which is about the current project: for another one Lab asks first whether to use it. A dataset shows
all that the server tells about it, and a job opens on the Jobs page.

While the server is asked for what a page is about, a spinner is in its place.

What `neuromz` changes about projects, the page changes with the same requests:

| On the page | `neuromz` |
|---|---|
| "+ New project" | `project create NAME`, for an admin also `--owner USER` |
| "Use this project", "Use my default project" | `project use NAME`, `project use -` |
| "Delete" | `project delete NAME`, with `--force` when something is in it |
| "Give a role…", "Remove" | `grant USER ROLE`, `revoke USER` |
| Models: "Copy", "Grow", "Rename" | `models copy`, `models grow`, `models rename` |
| Models: "Delete latest", "Delete" * | `models delete --latest NAME...`, `models delete NAME...` |
| Datasets: "Upload…" | `datasets upload FILE...`, with `--format`; for a model that reads images as `-m NAME datasets upload` |
| Datasets: "Derive" | `datasets derive NEW --from OLD --columns-file FILE` |
| Datasets: "Delete" * | `datasets delete NAME...` |
| Datasets: "Delete by name…" | `datasets delete START*` |
| Datasets: "Delete all…" | `datasets truncate` |
| Jobs: "Cancel", "Retry", "Delete" * | `jobs cancel ID...`, `jobs retry ID...`, `jobs delete ID...` |
| Jobs: "Pause", "Resume" * | `jobs pause ID`, `jobs resume ID` |
| Jobs: "Start first", "Start before" | `jobs move ID --first`, `jobs move ID --before ID2` |
| "Change a limit…" under the limits | `settings set KEY VALUE --project NAME`, with `inherit` as the value |

The button at the end of a row has what can be done with that one. Those with a * can be done with several at once.
Rows are selected as in most programs, with the mouse or the keyboard:

| In a table | What it does |
|---|---|
| a click on a row | selects that one only |
| Ctrl+click, a click on its checkbox | adds it, or takes it away |
| Shift+click, Shift+Up and Shift+Down | select from there to here |
| Ctrl+A, the checkbox beside the titles | all rows of the page |
| Up, Down, Page Up, Page Down, Home, End | go to another row, and Space selects it |

These are about the page that shows. What is selected on the other pages stays while rows are added, and goes with a new
selection. "Select all" is about all that the table has, on every page. Lab asks once and lists every name, then does
them one after the other as `neuromz` does, whatever becomes of each, and says which ones failed, and why. These stay
selected. Deletes are one command with all the names, as `neuromz` takes them: when the server refuses one of them,
nothing is deleted, and the page says why.

A delete of models, versions or datasets first runs its command with `--dry-run`, and Lab's dialog shows what the
server listed: each one with its size and the space that deleting it really frees, what it takes along (a model's
versions, a dataset's parts), and what stays and why, in the server's words ("frees 0 B: the other versions use the same
files"). Once the user agrees, the command runs with `--yes`. While a job waits for a dataset, runs or is paused on it,
the server refuses to delete it, and the dialog says which jobs, and only closes. A server before NeuroMZ 2.3 cannot
tell what a delete frees: the dialog shows the listed size and says so. "Delete by name…" and "Delete all…" need a server
of NeuroMZ 2.3 or later (`datasets-delete-many`), and are not there otherwise. The Datasets table's "Parts" says how many
parts the server keeps beside a dataset that it split before 2.3, and their size: "4, 3.2 MiB" (in a narrow window,
the dataset's dialog says it).

"Delete" and "Remove" ask first. The question about a project names it, and says what is deleted with it; what was
added since then, the server does not delete, and the page says so. Only the owners of a project and the server's
admins see "Delete", "Give a role…" and "Change a limit…", each of which opens a dialog, as Lab's other changes do. The checkboxes and the buttons of the rows are there for
one's own models, datasets and jobs, and for those who may change all; who may train may also make new ones from any.
Nobody can delete the project `default` or take a project from its owner.

### Collections

A collection holds texts and their vectors, made by one text model, and is searched by meaning (`neuromz collections`,
`search`). On a server with the capability `collections` (NeuroMZ 2.3) a project has a fourth tab, "Collections",
after "Jobs", for everybody in the project; an older server does not have it, and the tab is not there. On this computer
a text model's file has the tab, the last one of its page: the collections there are the files `NAME.nmzc` in the
model's folder (with their index `NAME.nmzc.hnsw`), made by that model.

Its table has what `collections list` says of each: name, the model that made its vectors (on a server also its
version, and the version now when the model has been trained since: "words (v3, now v5)"), items, size (with its index),
whether it has an HNSW index, owner and when it changed. A click on a name shows all of it, as `collections show` does.
The row's menu searches in it, adds a text or files, removes items and deletes it:

| On the page | `neuromz` | Who |
|---|---|---|
| "Create…" | `collections create NAME`, with `-m MODEL` (here the model of the page) | trainers |
| "Add a text…" | `collections add NAME TEXT` | trainers |
| "Add files…" | `collections add NAME --file FILE... [--chunk N] [--overlap N]` | trainers |
| "Remove items…" | `collections remove NAME ID...`, or `--source FILE` | trainers |
| "Delete…" | `collections delete NAME`, the server's dry run first, then `--yes` | its owner, the project's owner, an admin |
| the search | `search NAME TEXT [--k N] [--exact]` | everybody in the project |

A name that is a plain number is refused: `generate --context N` is a smaller window. "Add files…" takes files, globs,
folders and `@LIST` files as "Upload…" does, and the length of a chunk and the overlap in tokens (none: the settings'
`collections.chunk_tokens` and `collections.chunk_overlap`, the server's or those of `client.conf`). It shows the
progress as an upload does: on a server the upload, and then the server's collect job as it cuts and embeds the chunks
("job j4 running: bytes 12000/48000 25%, 120 chunks cut, 118 added": the bytes as `neuromz` follows the job, the
chunks and items as the job's status says them, asked at most twice a second; an older server says only the bytes);
here the chunks as they are embedded. Closing the dialog stops the upload, or
leaves the job to go on, as `--detach` does. "Delete…" asks first, with what the delete frees and the items that go. On a
server with collections the project's line of what it stores says their part ("models 56.8 KiB · datasets 23.4 KiB ·
collections 412.8 KiB · the rest 11.9 KiB"), and the table of projects has a "Collections" column; when the list of
the collections has other sizes than the usage counted (one was added or removed after the check, by Lab or by
`neuromz`), the usage is asked again.

The search box under the table searches the chosen collection for a text (`\n` a line break): its nearest items, best
first, with their score (cosine similarity), the start of their text, and where they came from ("rain.txt:12", the file
and its line, or "a text"); a click on one shows its whole text. "How many" empty is the setting `collections.search_k`;
"Exact" reads every vector, also where the collection searches through its index. The line above the results says which
search it was.

The project in use is remembered in `client.state`, for `neuromz` too. Until Lab closes or changes the profile, it also
comes before `NEUROMZ_PROJECT` and the `project` of the profile. When it is deleted, it stays the current one, as with
`neuromz`, and the page says that it is not there. This computer has no projects: they are a server's.

## Models

The models of the current project, as `neuromz models list` has them, in the same table as on a project's page: name,
parameters, saved versions, size, the size with all saved versions, owner, the job that made it, and time. "Models" in
the side menu always opens this list at its top, as each entry there opens the first view of its page. The list stays
sorted as it was then, and its search is empty.

A model's page has the way back at the top ("Models › xor"). Then come its name, what is known of it in one line, and
what can be done with it. Under them are four tabs, each with a table: "Layers", "Versions" (`NAME@LABEL`, the newest
first, with the losses that their jobs ended with), "Jobs" (the newest first) and "Settings". They show what
`show --full`, `models list` and `status MODEL` say; the rest of it is under "Details", which opens with a click. A
version opens the same way, and has no versions of its own. "Edit" beside a setting opens a dialog for that one, which
says what it takes and does not close while the value is refused.

A text model has more tabs: "Tokenize" (`tokenize TEXT`), "Predict" (`predict TEXT --top N`), "Build" and, for a BPE
model, "Vocabulary" (`show vocab --full`, `vocab remove`). "Build" builds a text one unit at a time, as
`generate TEXT --top N` does: a text to begin with (none: the model begins a text), how many candidates to list, and
"Start". The text so far shows as the text itself, above the most likely next units, each with its number, what it adds
(a space as ␣, a line break as ⏎, as `tokenize` shows them) and its probability. A click on one adds it, and the next
ones are listed; Enter in the count lists them again with that many. "End" shows the whole text, to copy, and how many
units were chosen. It is there on this computer, and on a server with the capability `predict-ids` (NeuroMZ 2.3) for
everybody in the project. With collections (here, or on a server with `collections`) its "Context" chooses one of this
model's collections, and "Items" how many of its nearest items (none: the model's setting `context-k`): "Start" asks
`generate TEXT --context NAME --k N --prompt-only` for the text the model reads, those items before the text in the
model's layout (its settings `context-layout` and `context-item`), and the text is built after it. The items it used
show above the text, each with its score and where it came from, and those left out because they did not fit the
model's window. When the model changes meanwhile (another version, tokens removed), the next choice is
refused, in the command layer's words, and the text can be begun again.

The text to begin with is read as the program reads a text it is given: `\n` is a line break and `\\` a backslash
(`generate TEXT`), as are the texts of the Run page and the sentence of the Network tab.

"Network" (after "Settings") walks through the whole network, whatever its size. Each stage (a layer, or a part of
one, as `show stages` names them) is a column of neurons, drawn as circles, with the net's input first; the lines into a
neuron are its weights, coloured by them, from the neurons of the stage it reads. Several stages show side by side, as
many as the window is wide, and as many neurons of each as it is high. The bar at the top names every stage: a click on
one shows a spinner until what shows there has come, and then the view is there, with what the stage reads before it.
The wheel scrolls the neurons of the column under it, with Shift (or sideways) the columns; a drag of the background, the
arrow keys, Page Up and Page Down and Home move the view too. There is no zoom out. A click on a neuron shows its bias,
on a line its weight (of a convolution's line, its kernel), as `show weights --stage S --units A-B [--inputs C-D]` shows
them. Only what is in view and next to it is read, and what the view has left is freed: all of it together stays within
`explore_memory_kb`, and the line under the view says how much it holds. On this computer the weights are read from the
model's file, slice by slice, without loading the model; on a server only the slices asked for are sent, never the
model.

For a text model a sentence can go through the network (written as the Build tab's text, with `\n` for a line break):
"Run" reads it, and then each neuron shows its A under its number, and the lines into it light up by its A; a click on
it shows its Input, Z and A at the token chosen beside the sentence (the last one at first), as `show values --text T
--pos P --stage S --units A-B` does. On this computer a sentence's pass needs the whole model in memory: it is loaded
for the pass and kept for the next one only while its weights fit in `explore_memory_kb` (a bigger model is loaded again
for each sentence); on a server the server runs it. When the model changes meanwhile (another version, the file written again), it is
read again as it is now. The tab is there on this computer, and on a server with the capability `explore` (NeuroMZ 2.3)
for everybody in the project; an older server does not have it, and the tab is not there.

| On the page | `neuromz` | Who |
|---|---|---|
| "Import…" | `import PATH`, with `--name` and `--overwrite` | trainers |
| "Upload…" | `load FILE.nmz` | trainers |
| "Load", "Unload" | `load NAME`, `clear` | everybody in the project |
| "Copy…" | `models copy NAME NEW`, with `--overwrite` | trainers |
| "Grow…" | `models grow NAME --add N`, with `--as NEW` | who may change it; trainers into a new model |
| "Rename…" | `models rename NAME NEW` | who may change it |
| "Reinitialize…" | `reinit [SEED]` | who may change it |
| "Edit" beside a setting | `set NAME VALUE` | who may change it |
| "Delete its data…" | `datasets delete -m NAME` (a server of NeuroMZ 2.3 or later) | trainers |
| "Delete latest…" * | `models delete --latest NAME...` | who may change it |
| "Delete…" * | `models delete NAME...`, of a version `NAME@LABEL` | who may change it |
| "Download…" | `save FILE`, with `--no-optimizer` | everybody in the project |
| "Train" | `train`, on the Train page | trainers |
| "Network" | `show stages`, `show weights --stage S`, `show values --text T --stage S` | everybody in the project |

All but "Edit" are on the model's page and in the "⋯" menu of its row. Those with a * can be done with several at once,
as on a project's page: models in the list, and versions in their tab.

While the number of blocks is typed, "Grow…" says what the model becomes: its parameters, as the library counts them
for the model with those blocks more (what `models grow` then says), and the size of its weights.

Who may change a model are its owner, the project's owners and the server's admins. A saved version never changes: it
can be loaded, copied, grown into a new model, downloaded and deleted. The questions before something is deleted list
what goes and the space that frees, as on a project's page. An older version that keeps its weights only (the server's
`[storage] version_optimizer_state`) says "weights only": it runs, is tested and copied as before, and a training from it
starts the optimizer's state from zero, which the job's page notes, as `jobs show` does.

The page shows at once what the list of models tells of the model (its versions, their sizes), and its layers,
settings and jobs when they come: for its structure the server reads the model's whole file.

Lab works with a model on its server. A download is only for sending the model elsewhere. It goes on where it was
interrupted, and is checked against the server's SHA-256; a file that is there already is replaced only when you say so.
The loaded model is Lab's until it closes, or another project or profile is used.

"Upload…" and "Import…" are over the list. A file, or a checkpoint made elsewhere (`.safetensors`, `.gguf`, `.bin`,
`.onnx`, or its folder), becomes a model of the project, named after the file unless another name is typed, and is
loaded. What the server has already is not sent again, and a model that has the name is replaced only when you say so.
The dialog shows the bytes, the percent and the time left. "Cancel" ends it; the server keeps what it got, and the next
time it goes on from there.

On this computer models are files: `neuromz` has no list of them there, and so the page has none. "Open…" opens one,
and "Import…" writes a checkpoint as a file, `import PATH -o FILE.nmz`. Its page has "Copy…" (`models copy`, or without
the optimizer's state `save FILE --no-optimizer`), "Grow…" (`models grow`, in place or into another file),
"Reinitialize…" and "Edit" beside a setting (`-m FILE reinit` and `-m FILE set`, with `-o FILE`). The file stays as it
was until all of the new one is written.

## New model

"New model" on the Models page opens a form for all that `neuromz new` takes: the six kinds of model (numbers, image,
time series, text, text about an image, image from a text), every kind of layer and every option, with what holds
where nothing is written. The layers are a list: each can be added after another, edited, moved, deleted and repeated
any number of times, also those in a residual group, `res( … )`. A model that reads an image and a text has a list for
each of them, and one for the layers after they are joined.

The command under the form is the one to give to `neuromz` for the same model; it can be selected and copied. A moment
after each change NeuroMZ's own library reads it, without making the model: what is wrong shows beside the field or the
layer that it is about, in the library's own words, and "Create" waits until nothing is. The number of parameters, the
size of the weights and the memory for training come from the library too. A model is made here only to be counted
while it takes at most 512 MiB (`check_memory_mb = N` at the top of `client.conf`, before any profile, sets another
size); a larger one is counted from a smaller one, with the layers that repeat left out, while that takes at most
1024 MiB (`check_short_memory_mb`), and has no figure for its training; and when only the server knows the size
of a vocabulary, the page says so.

"Create" makes the model in the project in use. A text for the vocabulary goes to the server first, under the name that
`neuromz` gives it, if the server does not have it. Without a name, the server's model gets one as with `neuromz`. On
this computer the model is a file, `NAME.nmz` in the folder that the form names, and its page shows its layers and
settings. "Why it is made so" on the page of the new model has a line for each choice, as `new --explain`, until you
open another model.

"Start from a preset" fills the form as `new --preset NAME`, and says what the preset is for. "Save as preset…" keeps
the form as one (`preset save`), "Delete preset…" deletes the chosen one, and "Restore presets…" writes those that come
with NeuroMZ again (`preset restore`). They are the files of `neuromz`, in the folder `presets` beside your
`client.conf`, and Lab treats them as it does: those that come with NeuroMZ are written the first time, one that you did
not change follows a newer version, and one that you changed or deleted stays so.

Not on the page are `--device`, which is about the program's own work, and `-o`, for which there are the name and the
folder.

## Train

"Train" in the side menu, and on a model's page, opens a form for what `neuromz train` takes. The model is the loaded
one or another of the project, also one of its saved versions, which needs a name for the copy that is trained. The data
are files of this computer, patterns, folders, `@LIST` and the datasets of the server, any number of them; and up to 16
of them validate. Every option of `train` is a field, with the value that holds when it stays empty: the model's own
settings, or what `neuromz` does without the option. Those that only a server knows are not there on this computer.

The command under the form is the one to give to `neuromz` for the same training; it can be selected and copied. A
moment after each change it is checked by the rules of `neuromz`: what is wrong shows beside its field, and "Start"
waits until nothing is. A role that only reads has no "Start".

"Convert a CSV…" over the data writes a CSV as a `.nmzd`, which is read faster, and adds it. It does what `neuromz
pack` does, and has its options: `--out`, `--header`, `--no-header`, `--delimiter` and `--f64-columns`.

On a server, "Start" sends the files that the server does not have, with the bytes, the percent and the time left.
"Cancel" ends that, and nothing is trained; what the server got is kept, and the next time it goes on from there. Then
the jobs are queued, and the monitor of the plan opens, or the page of the job when it is only one. What the program
says of the plan is on top of the monitor: how many stages there are, how the server cut the files and which jobs they
are. Nobody can say that before, since a server tells its limits for a stage only with its answer. What the server
refuses shows in its words, beside the field if it is about one. To leave the page stops neither the files nor the
training. With "Only queue it", `--detach`, the page stays open.

Rows, windows, lengths, positions and the other sizes of data are whole 64-bit numbers, here and on the Run page,
bounded only where `neuromz`, the protocol or the library bounds them. A server before NeuroMZ 2.3 cannot read one
past 2,147,483,647: such a request is not sent to it, and the page says why, as the protocol words it
(`payload_too_large`, with the server's address), beside the field; everything smaller works with it as before. A job
has any number of tags, each of any length, and a training any number of validation files; paths have any length. A
server before NeuroMZ 2.3 takes at most 4 tags of 24 characters, 64 validation files, a test of 1,000,000 rows at once
and the other bounds of NeuroMZ 1.2: `neuromz` does not send it more, and Lab shows what it says, as it says it. The
counts of a run (`--count`, `--top-k`, `--steps`, `--batch`, `--repeats`) and the layer and head that it looks at are
whole 64-bit numbers, too: what is too many for the model, the library or the server, they say. On the New model page
the input, each layer's number and each value of a layer are kept whole, of any length.

On this computer Lab trains the model itself, one at a time, with the same library and to the same result: the file is
the one that `neuromz` writes, to the last bit. It is written over the model, or into the file named for it. The page
shows how far it is; "Stop" ends it after the batch that it is at, and keeps the model as it is then, and so does
closing Lab. While it trains, checkpoints are written as by `neuromz`.

Not on the page are `--every`, `--quiet`, `--verbose` and `--json`, which are about what the program prints.

## Jobs

The jobs of the current project, as `neuromz jobs list` has them, the newest first: id, model, kind, state, stage,
data, progress, when it started and how long it has worked, its place in the queue, its owner and its tags. A list
beside the search shows only the jobs in one state, as `--state`, or those in the queue, as `jobs queue`. The lists above
it show the jobs of all projects that you see, as `--all-projects`, only those with a tag, as `--tag`, and only those of
a batch, as `--queue-batch`. The tab "Batches" has what `batch list` says; a click on a batch shows its jobs, as `batch
show`.

| On the page | `neuromz` |
|---|---|
| "Cancel…", "Retry", "Delete…" * | `jobs cancel ID...`, `jobs retry ID...`, `jobs delete ID...` |
| "Pause", "Resume" * | `jobs pause ID`, `jobs resume ID` |
| "Start first", "Start before…" | `jobs move ID --first`, `jobs move ID --before ID2` |
| "Prune…" | `jobs prune`, with `--state`, `--older-than`, `--model`, `--tag` and `--all-projects`; first with `--dry-run` |
| "New batch…" | `batch create [LABEL]`, with `--jobs` |
| "Cancel…", "Delete…" of a batch * | `batch cancel B...`, `batch delete B...` |
| "Save as…" on a prediction's page | `jobs output ID --out FILE` |

They are there for one's own jobs, and for all jobs for the project's owners and the server's admins. A reader whose
login may train has "Cancel…", "Retry", "Pause", "Resume", "Start first" and "Start before…" for their own jobs; any
other reader only looks. Those with a * can be done with several at once.

The state of a job has the same colour everywhere, on its word only: running is blue, with a dot; paused is orange, failed and interrupted are red, queued is grey, cancelled is dark grey, and succeeded is as other
text.

A job opens with what `jobs show` says and the same commands. While it works, its percent, epoch,
losses and time left are asked every second. A training job shows the losses of each of its epochs, in a chart and in a
table, as `jobs show --json` has them. A prediction shows the first 256 KiB of its rows, and "Save as…" saves
all of them; an importance job shows its ranking, also of the groups that it has measured so far, as `jobs output`;
and a training job with `--sample` shows what the model wrote.

"Open monitor" on Home, on a model's page and on the page of a job in a plan shows what `jobs wait MODEL` shows: each
stage of the model's plan with its state, its losses and its time, how far the running one is, the time left for it and
for the plan, and a chart of the losses. From a job it is the plan of that job; else the one that `neuromz` would wait
for: of the oldest job that has not ended, or the newest plan. Without a plan it shows the model's jobs that have not
ended, in turn. It shows at once what the window knows already, and the rest when the server tells. Its stages come in
pages of 50. "Copy all" and "Export" copy the plan and its stages as JSON, or save them into a file; "Copy" on the
running stage copies that one. To leave the page ends only the watching. The Jobs page and a job's page are built when
they are opened, and freed when they are left.

## Run

"Run" in the side menu, and on a model's page, runs a trained model in the ways that `neuromz` does. The model is the
loaded one or another of the project, also one of its saved versions, or a file on this computer. What it can do depends
on what it is:

| On the page | `neuromz` | For |
|---|---|---|
| "Write text" | `generate [TEXT]` | a text model, also about an image |
| "Chat" | `chat` | a text model that was trained on turns |
| "Draw from a text" | `generate TEXT --out FILE.png` | a diffusion model |
| "Make an image from an image" | `generate --image FILE --out FILE.png` | a model whose output is an image |
| "Predict from numbers", "Predict rows of numbers" | `predict N...`, `predict --rows FILE` | a model that reads numbers |
| "Predict one row of data" | `predict --sample N` | the same, but for one whose output is an image |
| "Predict all rows of data" | `predict --data FILE` | a model that reads numbers |
| "Test it on data" | `test DATA` | every model |

Every option is a field, with the value that holds when it stays empty: the one saved with the model, as its length or
its temperature, or what `neuromz` does without the option. The command under the form is the one to give to `neuromz`
for the same run. A moment after each change it is checked by the rules of `neuromz`: what is wrong shows beside its
field, and "Run" waits until nothing is. What only the server can refuse, it says when it runs; a size past
2,147,483,647, which a server before NeuroMZ 2.3 cannot read, is not sent to one, as on the Train page.

For "Write text" and "Chat", "Sees so much at once, or a collection" takes a number (`--context N`, a smaller window)
or the name of a collection (on this computer its file): `--context NAME`, with "Items of the collection" as `--k N`.
The nearest items come before the text (before each line of a chat) in the model's layout; the notes of the run say
which items it used (`context` of `--json`), and those that did not fit the window, and a chat shows them as notes
before each answer.

One thing runs at a time. What comes of it shows under the form, the newest first, and stays there until Lab closes
(the last 40), to compare runs: a text as it is written, numbers, the images, the figures of a test and how often it
took one class for another, and the files that were written. Without a seed `neuromz` takes another one each time; Lab
says which it was. "Stop" is there where Ctrl+C keeps what there is: while a text is written, and while Lab waits for a
job of the server that writes rows into a file, which goes on there. Everything else ends by itself. A text that is
being written stays where the user scrolls in it, and what is selected in it stays selected. While a job of the server
waits for its turn, the result says so.

A chat goes on until "End chat". Its options hold for all of it, "New conversation" is `/reset`, and the command shows
what was said as `--say`. It is one of the results when it has ended.

"Copy" at a result copies it as JSON, a list with one object: the model, the version, the mode, what was given, every
option by its name in `neuromz`, the seed, the command and the output. "Copy all" copies all results that way, the
newest first, and "Export" saves the same list to a file. The images of a result are saved first, into a folder that the
user picks (for "Export" the file's), and the output has their paths; no file there is replaced.

| Mode | "output" |
|---|---|
| `generate` | the text that the model wrote; for more than one a list with the seed of each; for images their files |
| `chat` | the messages in their order, each with `from` (`user`, `model`, or `note` for what Lab says) and `text` |
| `predict`, `test` | the table, an object for each row with the titles of the columns |

An option without a value is `true`, one that is given several times is a list.

A role that only reads can run all of these, but cannot send files to a server: it has the server's datasets.

"Look inside" shows how a model works, line by line as `neuromz` writes it. Which of these there are depends on the
model:

| On the page | `neuromz` |
|---|---|
| "Rank its inputs" | `show importance`: by the server as a job, which "Only queue it" leaves alone |
| "Trace a sample" | `trace`, also into a JSON file |
| "Make one step of training" | `step`; the changed model goes into the file or the name that is given |
| "Check its gradients" | `gradcheck` |
| "Compare what models remember" | `compare`, up to six models |
| "Show a row of data" | `show sample` |
| "Weights", "Filters", "Vocabulary", "Parameters", "Gates", "Attention" | `show weights`, `filters`, `vocab`, `params`, `gates`, `attention` |

They copy and export as the other results, with the text as "output".

Not on the page are the options `--json`, `--quiet` and `--verbose`, which are about what the program prints.

## Server

"Server" in the avatar's menu opens a page about the server itself, and the user's account there. At its top are the
server's address, "admin" for an admin, and the profile, the server's version, how long it has been up and how you
signed in; and its buttons:

- Overview: `show server --full` and `show device --full`, with the versions of Lab, of the library and of the
  protocol, as `version --full`. On this computer the entry is called "This computer", and this is all of the page.
- Storage: `show storage --detail`, how much of each kind is stored, and each thing with its size. A server with
  collections says their part: it is on a line of its own, and "Datasets" is then the datasets without them (the server
  counts them among the datasets, for older clients).
- Limits: `settings show --user`, and the server's own, as `settings show --system`.
- Users: `user list`, with the number of tokens of each.
- Tokens: `token list`. "New token…" makes one, with a scope, a time after which it expires, and shows it once.

An admin sees all users and tokens (`token list --all`), and chooses whose storage and limits show: a click on a user
does that, too. "New user…", "Set password…", "Delete…", "Change a limit…" of a user (`user quota`, `settings set
--user`, in a dialog) and "Release GPU" (`release`) are there only for an admin. The server's own limits are its
configuration file's: `settings set --system` is refused for every role, so Lab offers no change of them. Who is none sees their own account, and makes and deletes their
own tokens. "Change password…" (`user passwd`) is there for who signed in with a password: Lab uses the new one from
then on, and writes it into the profile only when "Save password" is checked.

## Build and run

It needs CMake 3.24, a C11 compiler and these checkouts. Nodis finds SDL3, SDL3_ttf and SDL3_image, or fetches them.

| Checkout | Where | Elsewhere with |
|---|---|---|
| Nodis, branch `main` | `../../nodis` | `-DNODIS_LOCAL_PATH=PATH` |
| neuromz | `../neuromz` | `-DNMZ_LOCAL_PATH=PATH` |
| neuromz-protocol | `../neuromz-protocol` | `-DNMZP_LOCAL_PATH=PATH` |
| neuromz-client, the command layer | `../neuromz-client` | `-DNMZC_LOCAL_PATH=PATH` |

Every command Lab runs, of a model, a training, a run or a change, is the `neuromz` program's command, run by its
command layer (neuromz-client): the command that a page shows as "The same command" is the one that runs, with the
same checks, results and messages.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/neuromz-lab
```

## Tests

They run the app without a display, and with a home folder of their own. The smoke test goes through the pages and the
menus. The config test reads sample files, and checks that `neuromz` reads the same from them. The profile test changes
such files, and compares them to the last character. The connect tests start a `neuromz-server` of their own on a free
port, stop it and start it again; they never read your configuration. The home tests compare the Home page with what
`neuromz` says, also while a small model trains (this needs the program `script`, of util-linux), and create projects,
also over a slow connection. The projects tests do the same for the Projects page: they open, use, delete and share
projects there, and compare the lists and `client.state` with those of `neuromz`; one goes through 80 projects with the
keyboard. The items tests do it for what is in a project: they sort, search and turn the pages of its tables, select
rows in them with the mouse and the keyboard, give each command there to one or several, and with `neuromz` to copies
of them, also when one of several fails; and they look at the columns as the window gets narrower and wider. With 1,000
models, 1,000 datasets and 1,200 jobs nothing on that page may hold the window for 50 ms (in an optimized build): the
processor time of the window's thread, counted in times of a reference work that it does just before, so that what
else runs on the computer makes neither smaller nor larger (20 times; 2.5 ms on the laptop where the 50 ms was set).
A pass that is made slow on purpose must fail it. A server of a test is waited for until it listens, or has ended. The
models tests do the same for the Models page and for each tab of a model, with 1,000 models and 100 versions of one.
They give each command there and with `neuromz` to a copy of the model, and compare the two files to the last byte. The
jobs tests do it for the Jobs page: the list and each state, the commands, a job while it runs and after it, its
output, and a plan of three stages while `jobs wait` follows it too; and they measure the page with 1,200 jobs and a
plan of 100 stages. The batches tests make, cancel and delete batches there, choose the jobs of a tag, of a batch and
of all projects, and compare the epochs of a job with those that the program has. The server tests make users and
tokens there, sign in with them, change passwords and limits, and compare each tab with what `neuromz` says, as an
admin and as one who only reads. The here tests do with presets and with a model's file what `neuromz` does with others, and compare the files to the
last byte. The new model tests build models of every kind in the form with the mouse and the
keyboard, give the command that it shows to `neuromz`, and compare the two models to the last byte and the parameters
that both say; make every kind of mistake, and look at where it is said. The train tests start a training of each kind
on the Train page, give the command that it shows to `neuromz` for a model that is the same, and compare what both ask
the server for, what they say of the plan and the two trained models, on this computer too; they cancel an upload over
a slow connection and go on with it, and make every kind of mistake, which `neuromz` has to refuse as well. The run
tests run a model in each way on the Run page, give the command that it shows to `neuromz` with the same server, and
compare the texts, the numbers and the files to the last byte; they chat, stop a long text, stop waiting for a job, and
make every kind of mistake. The collections tests create a collection in the Collections tab, on a
server and on this computer, add a text and a file to it (and see its progress), search it (also exactly), remove an
item and delete it, comparing each with `collections show`, `search` and `collections list`; a reader may only search,
and the Build tab's context uses the items of `generate --context NAME --prompt-only`. The look tests do the same for each view under "Look inside", for every kind of model, and
compare its lines with those of `neuromz`. The network tests walk through a text model in the Network tab, on this
computer and on a server: they go to stages by the bar, compare the bias of a neuron, the weight of a line and the
Input, Z and A of a sentence (with a line break in it) with what `show weights` and `show values` print, count that the
server was asked only for slices, and walk every stage with an `explore_memory_kb` smaller than the model, while the
explorer holds no more than it and frees what the view left. All of these do it as an admin or owner and as users with fewer rights. The
switch tests go from one profile to another, between two servers and this computer, and to servers that are down or
never answer. The settings tests edit, add, test and delete profiles in the Settings page, and give passwords in the
dialog, and correct what keeps Lab from connecting. Two of them do it with a disk that needs a second for each write,
which the window must not feel. They count in the server's audit log how often a refused login is tried. The size tests
look at every page in the window's least size, which Lab works out from its own parts (`lab_app_min_size`), and at the
side menu and a long command on a screen that is lower than that, also with a display scale of 2. Both programs are
built from `../neuromz-cli` and `../neuromz-server`, or named with `-DLAB_CLI_PROGRAM=FILE` and
`-DLAB_SERVER_PROGRAM=FILE`.

No test may reach your own configuration, or a server that is not its own. Each test program has a guard
(`tests/testing.c`) that refuses to start unless `NEUROMZ_CLIENT_CONFIG` and `HOME` are inside the temporary folder
(`TMPDIR`, else `/tmp`; `TEMP` on Windows), and refuses a configuration with a profile on one of the hosts in
`-DLAB_TEST_FORBIDDEN_HOSTS=...` (the production server by default). ctest gives every test such a configuration (one
that is not there) and a home folder in `LAB_TEST_GUARD`, before the test sets its own. While a test runs, the guard
also watches the variables it sets, the configurations it writes, every command of the command layer and every
connection of Lab, and ends the test on a host in that list. The `guard-*` tests prove that it refuses each of these.
Run a test program by hand only with those two variables set to a folder in the temporary folder.

```sh
ctest --test-dir build --output-on-failure -j4
cmake --build build --target sanitize   # the same under AddressSanitizer and UBSan, in build-san/
```

Under Helgrind they need `--suppressions=tests/helgrind.supp`, for the flag that stops a request.

## Files

| Path | What it is |
|---|---|
| `src/main.c` | the program |
| `src/app.c` | the window, and what changes more than one part of it |
| `src/topbar.c` | the name, the loaded model, the avatar and its menu |
| `src/sidemenu.c` | the menu at the left, which scrolls in a low window |
| `src/pages.c` | the pages of the main area |
| `src/home.c`, `src/newproject.c` | the Home page; the "New project" dialog |
| `src/projects.c`, `src/project.c` | the Projects page; all about one project |
| `src/items.c`, `src/itemactions.c` | the tables of models, versions, datasets and jobs; what can be done with one or several |
| `src/changer.c` | what pages with changes share: the question before one, the change, and what became of it |
| `src/table.c`, `src/names.c` | what is around Nodis's table: sorting, search, pages and a selection; a set of names |
| `src/dataset.c` | the view of a dataset, and the dialog that derives another one |
| `src/models.c`, `src/model.c`, `src/modelforms.c` | the Models page; all about one model; the dialogs of its commands |
| `src/newmodel.c`, `src/presetforms.c`, `src/layerform.c`, `src/entry.c` | the New model page; its dialogs about presets; its lists of layers; one of its fields |
| `src/train.c`, `src/trainform.c` | the Train page; what `neuromz train` takes, and how the form is written as its command |
| `src/run.c`, `src/runform.c` | the Run page; what `generate`, `chat`, `predict` and `test` take, and how the form is written as their command |
| `src/results.c`, `src/talkview.c` | what came of the runs; a chat |
| `src/commandbox.c` | the command under the form of the New model, the Train and the Run page, with all of its lines |
| `src/subject.c` | the model that the Train or the Run page is about: how it is chosen, and what is known of it |
| `src/sourcelist.c`, `src/chooser.c` | a list of files and datasets; a dropdown with names from the server |
| `src/spec.c` | what `neuromz new` takes: the kinds, the layers and the options, and how a model is written as its command |
| `src/jobs.c`, `src/job.c`, `src/plan.c`, `src/jobforms.c` | the Jobs page; all about one job; the monitor of a plan; the dialogs |
| `src/jobcells.c` | what is said about a job wherever it shows, the colour of its state, and how far one is that works |
| `src/projectlist.c`, `src/card.c`, `src/blank.c` | what pages share: the list of projects, the top of a page and its cards, and what shows without a connection |
| `src/rows.c` | a list of any length, which changes only the rows that differ, a few in each pass of the window |
| `src/form.c`, `src/setform.c` | a dialog with fields; the limits of a project or a user, and the dialog that sets one |
| `src/serverpage.c`, `src/serverforms.c` | the Server page; its dialogs about users, passwords and tokens |
| `src/settings.c` | the Settings page |
| `src/password.c` | the dialog that asks for a password |
| `src/statusbar.c` | the connection, at the bottom |
| `src/connection.c` | the colour and the texts of each state of the connection |
| `src/assets.c`, `src/ui.c`, `src/format.c` | loading the fonts and icons; helpers to build nodes; times and sizes as text |
| `src/backend/backend.c` | what talks to NeuroMZ: a thread for the profile in use, which connects and checks; the UI sees `backend.h` and `status.h` only |
| `src/backend/config.c`, `src/backend/conffile.c` | the client configuration, and the format of its file |
| `src/backend/profile.c` | changes or deletes a profile in that file |
| `src/backend/refusals.c` | the logins that a server refused, in memory |
| `src/backend/state.c` | the projects that `neuromz project use` remembers, in `client.state` |
| `src/backend/server.c` | what a server says |
| `src/backend/jobs.c`, `src/backend/job.c`, `src/backend/plan.c`, `src/backend/states.c` | the jobs of a project, and the one that runs; all about one; the plan of a model; what the states mean |
| `src/backend/projects.c`, `src/backend/site.c` | the projects of a server, and all about one; the server itself, its users and their tokens |
| `src/backend/models.c`, `src/backend/structure.c` | the models of a project, and all about one; its layers and settings, as the library reads them |
| `src/backend/command.c`, `src/backend/check.c`, `src/backend/create.c` | the command of a new model; what the library says of it; the model made from it (`new`) |
| `src/backend/layer.c`, `src/backend/jsonread.c` | a `neuromz` command run by the command layer: its output, messages, progress and result; the result's JSON, read |
| `src/backend/order.c`, `src/backend/sources.c` | the parts of a training's command that the form marks; the files and names that it takes as data |
| `src/backend/submit.c` | a training on a server (`train ... --detach`): its jobs or its plan |
| `src/backend/trainer.c` | a training on this computer (`train`) |
| `src/backend/chore.c` | files sent as datasets or models (`datasets upload`, `load`, `import`), and `pack` |
| `src/backend/asking.c`, `src/backend/runner.c` | what a run's form lacks, said by its fields; a run and "Look inside", here or by a server, and its result |
| `src/backend/record.c`, `src/backend/json.c` | a result as JSON |
| `src/backend/talk.c` | a chat (`chat`), here or by a server |
| `src/backend/result.c`, `src/backend/text.c` | what came of a run; a text that grows |
| `src/backend/library.c`, `src/backend/presets.c` | NeuroMZ's library, for one thread at a time; the presets of `neuromz` |
| `src/backend/changes.c`, `src/backend/rights.c` | the changes on a server and to a model's file on this computer, each by its command; which role may make them |
| `src/backend/download.c` | downloads a model (`save`), or the output of a job (`jobs output`), into a file |
| `src/backend/name.c` | what is wrong with a name, in words |
| `src/backend/devices.c` | the devices of this computer, as `show device --full` tells them (the command layer's) |
| `src/backend/platform.c` | what differs between systems |
| `src/backend/presets.c` | the presets, as the command layer keeps them (those that come with NeuroMZ are its own) |
| `fonts/` | Inter and JetBrains Mono, copied next to the program |
| `icons/` | the icons that Lab uses, from Lucide, copied next to the program too |
| `tests/*_test.c` | the tests; `tests/testing.c` is what they share, `tests/scenario.c` runs the app with servers, `tests/shown.c` compares it with `neuromz`, `tests/made.c` makes models and data |
| `NODIS-NOTES.md` | what Lab needs from Nodis |

## Licence

MIT (see [LICENSE](LICENSE)). The fonts keep their own, the SIL Open Font Licence: `fonts/LICENSE.txt` (Inter) and
`fonts/LICENSE-JetBrainsMono.txt`. So do the icons, of [Lucide](https://lucide.dev), the ISC licence: `icons/LICENSE`.
