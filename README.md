# Additional by David:
1. Install Git

`git clone https://github.com/DavidVoellm/AI-Chess-Competition.git`

`cd AI-Chess-Competition`


## Run project with uv
Install uv

uv run ChessMain.py --agent1 MrRandom --agent2 MrRandom --verbose --time_control_human 15 --time_control_ai 5 --use_gui

> `uv run ChessMain.py --agent1 [*] --agent2 [*] --verbose --time_control_human [seconds for human player per move] --time_control_ai [seconds for AI player per move] --use_gui`
  
  For [*] you can put either 'MrRandom', 'Agent1', 'Agent2', 'Human', or a path to your agent file. 'MrRandom' will play
  completely random moves (valid moves). 'Agent1' will use the class Agent from 'student_agents/template.py' while 'Agent2' will use the class Agent from
  'student_agents/template2.py'. By entering 'Human' you act as the agent and can play yourself (if the gui is activated).
  WINDOWS USERS: Here you need to use one of the fixed arguments, it does not work to use the file path.

  for example:

  `uv run ChessMain.py --agent1 MrRandom --agent2 MrRandom --verbose --time_control_human 15 --time_control_ai 5 --use_gui`

### To install uv
`powershell -ExecutionPolicy ByPass -c "irm https://astral.sh/uv/install.ps1 | iex"`

## Use built in venv instead

`python3.11 -m venv .venv`

`.venv\Scripts\activate`

`pip install --upgrade pip`

`pip install pygame tk`

And then run the app:

`py ChessMain.py --agent1 MrRandom --agent2 MrRandom --verbose --time_control_human 15 --time_control_ai 5 --use_gui`
# Notes for Assignment 8 (Chess AI)
--------------------------------------------------------------------------------
- Chess Competition. Participate for a chance to earn bonus points for the exam

- We recommend using an IDE (like Pycharm) for working on this assignment.

- IMPORTANT: Please make sure you use python 3.11 for this assignment.

- First, you need to install the python packages pygame and tkinter by executing the following command in a terminal:
  § cd [path/to/projectfolder] (e.g. cd C:/user/downloads/chess)
  § python3.11 -m venv .venv
  § .venv\Scripts\activate
  § pip install --upgrade pip
  § pip install pygame tk

- The above is sufficient to run the game on the python native engine.
  We also provide an optimized engine that runs ~20x faster, but requires some additional steps:

  Windows & MacOS:

  1. Unzip either wheels-windows-latest.zip or wheels-macos-latest.zip depending on your OS.
  2. Make sure the unpacked wheels (.whl files) are in the wheelhouse folder, not e.g. in wheelhouse/wheels-macos-latest!
  3. Execute the following command while in the project folder (see setup step) and with the venv active
     § python -m pip install --no-index --find-links wheelhouse chessfast
  4. verify it worked
     § python -c "import ChessEngine; print('native engine:', ChessEngine.NATIVE)"
     should return "native engine: True"

  Linux:

  1. Build the engine by running the following commands while in the project folder (see setup step) and with the venv active
     § python setup.py build_ext --inplace
  2. verify it worked
     § python -c "import ChessEngine; print('native engine:', ChessEngine.NATIVE)"
     should return "native engine: True"

- The game gui can be started by running the script 'ChessMain.py' in the following way:

  § python3 ChessMain.py --agent1 [*] --agent2 [*] --verbose --time_control_human [how many seconds human player gets per move] --time_control_ai [how many seconds AI player gets per move] --use_gui
  
  For [*] you can put either 'MrRandom', 'Agent1', 'Agent2', 'Human', or a path to your agent file. 'MrRandom' will play
  completely random moves (valid moves). 'Agent1' will use the class Agent from 'student_agents/template.py' while 'Agent2' will use the class Agent from
  'student_agents/template2.py'. By entering 'Human' you act as the agent and can play yourself (if the gui is activated).
  WINDOWS USERS: Here you need to use one of the fixed arguments, it does not work to use the file path.

- By choosing in between 1 and 2 in 'Settings.json' you can choose whichever board you like.

- Please note that for the evaluation, --time_control_ai=20 will be used (pending further
  tests, a higher value may instead be used to account for the server running 
  the games being slightly slower, however your agent should be prepared for being 
  given less time than expected by registering preliminary moves)

- If your agent is still running after the time limit has passed, your agent will
  lose unless you have registered a preliminary move with update_move. See the 
  template student_agents/template.py for details.

- WHEN YOU WANT TO RUN ChessMain.py with '--agentx Agent1' you need to keep the file name 'template.py'.

- FOR THE SUBMISSION you must rename one of the template files in student_agents to the last name of both team members
  (e.g. rahim_hildebrand.py} for Rahim and Hildebrand). Keep the class name as 'Agent'. Your agent's
  functionality should be similar to the class MrRandom in 'agents/random.py'.

- You are not allowed to modify any other file in the program, so please make sure your agent works with the base version of the
  game as distributed. Do not split your implementation across multiple files. You may submit only one agent.
  The only permitted programming language is Python.
  !!! THIS RULE HOLDS REGARDLESS OF ***ANY*** VERBAL AGREEMENTS - IF YOU ARE UNSURE, ASK IN THE FORUM !!!
  !!! SUBMISSIONS VIOLATING THIS RULE WILL BE EXCLUDED FROM THE COMPETITION AND CAN NOT EARN ANY BONUS POINTS !!!
  !!! IT IS THE SOLE RESPONSIBILITY OF THE STUDENT TO ENSURE THEIR SUBMISSION WORKS & ADHERES TO THE RULES !!!

  Important: Please include some documentation for your agent as a separate pdf-document.
  Document which algorithm you are using, what the idea behind your heuristic/evaluation function is, etc.

- If you find any inefficiency in the code, e.g in ChessMain.py, ChessEngine.py,
  (or worse, bugs) and you can suggest any improvement, please send an email to
  dominik.hildebrand@uni-tuebingen.de.
  !!! Mails sent after 18.12.2026 may not be processed before end of the competition. !!!
  
- You are allowed to use any basic package in python that helps in your implementation.
  Basic includes anything included in python 3.11, numpy and what might be discussed in the forum.
  You can request additional packages, in this case please create a request using the Moodle forum.
  This is to ensure a fair competition, where everyone is aware of what packages can be used.
  When requesting a package, please make sure to include a reference to the libraries' documentation.

- Your agent must be single-threaded. A multi-threaded agent will not get any
  marks for the assignment and will be disqualified from the tournament. The scripts will run on CPU only.

- One agent is included in this framework to allow you to test your agent:

  - MrRandom: A very primitive agent that selects its moves randomly from the
    list of legal moves. Basically any agent should be able to beat this.

- Among other things, ChessEngine_py.py governs the chessboard layout and supports different chess variants.
  Feel free to explore them if you like, but remember to switch back to the variant of the competition.
  It also contains a few chess puzzles that a decent agent should be able to solve. They are provided so that you can
  quickly test your agent and will not influence evaluation in any form.

- AI Usage: Generally, the use of paid AI models (e.g. 'Pro plans') is disallowed for this tournament.
  Briefly disclose any AI usage in your agent's documentation (the accompanying pdf-document), especially which models
  and/or model provider you have used and for what reason.

