\NeedsTeXFormat{LaTeX2e}
\ProvidesClass{hcmut-report}

\DeclareOption*{\PassOptionsToClass{\CurrentOption}{extarticle}}
\ProcessOptions\relax
\LoadClass[9pt,a4paper]{extarticle}

% Encoding & math (use fontspec instead of T5 if compiling with XeLaTeX/LuaLaTeX)
%\RequirePackage[T5]{fontenc}
\RequirePackage{fontspec}
\RequirePackage{anyfontsize,amsmath,amssymb}

% Layout, graphics, tables, captions
\RequirePackage{geometry,graphicx,setspace,booktabs}
\RequirePackage[justification=centering]{caption}

% Citations, language & headers (use [english,vietnamese] for Vietnamese labels)
\RequirePackage[square,numbers,sort&compress]{natbib}
\RequirePackage[english]{babel}
\RequirePackage{fancyhdr}

% Metadata macros
\newcommand{\Month}{%
  \ifcase\month
  \or January%
  \or February%
  \or March%
  \or April%
  \or May%
  \or June%
  \or July%
  \or August%
  \or September%
  \or October%
  \or November%
  \or December%
  \fi
}

\newcommand{\@upperuniname}{Vietnam National University Ho Chi Minh City}
\newcommand{\@uniname}{Ho Chi Minh City University of Technology}

\newcommand{\@deptname}{Faculty of Computer Science and Engineering}
\newcommand{\deptname}[1]{\renewcommand{\@deptname}{#1}}

\newcommand{\@coursename}{Course name}
\newcommand{\coursename}[1]{\renewcommand{\@coursename}{#1}}

\newcommand{\@reporttype}{Assignment Report}
\newcommand{\reporttype}[1]{\renewcommand{\@reporttype}{#1}}

\renewcommand{\@title}{Report title}

\newcommand{\@advisor}{Advisor}
\newcommand{\advisor}[1]{\renewcommand{\@advisor}{#1}}

\newcommand{\@stuname}{Student Name}
\newcommand{\@stuid}{xxxxxxx}
\newcommand{\stuname}[2]{%
  \renewcommand{\@stuname}{#1}%
  \renewcommand{\@stuid}{#2}%
}

\newcommand{\@reportplace}{Ho Chi Minh City}
\newcommand{\reportplace}[1]{\renewcommand{\@reportplace}{#1}}

\newcommand{\@reporttime}{\Month~\the\year}
\newcommand{\reporttime}[1]{\renewcommand{\@reporttime}{#1}}

% Page layout & typography
\geometry{
  margin=2.5cm,
  includeheadfoot=true,
  headheight=15pt
}

\onehalfspacing
\raggedbottom
\renewcommand{\arraystretch}{1.2}

\setcounter{secnumdepth}{3}
\setcounter{tocdepth}{3}

\counterwithin{equation}{section}
\counterwithin{table}{section}
\counterwithin{figure}{section}

% Running headers & footers
\renewcommand{\headrulewidth}{0.4pt}
\renewcommand{\sectionmark}[1]{\markboth{\thesection.\ #1}{}}
\renewcommand{\subsectionmark}[1]{\markright{\thesubsection.\ #1}}

\pagestyle{fancy}
\fancyhf{}

\if@twoside
  \fancyhead[EL]{\small\scshape\nouppercase{\leftmark}}
  \fancyhead[OR]{\small\itshape\nouppercase{\rightmark}}
\else
  \fancyhead[L]{\small\scshape\nouppercase{\leftmark}}
  \fancyhead[R]{\small\itshape\nouppercase{\rightmark}}
\fi

\fancyfoot[C]{\thepage}

% Cover page
\newcommand{\coverpage}{%
  \pagestyle{empty}
  \vspace*{-3\baselineskip}
  \begin{center}
    \MakeUppercase{\@upperuniname}

    \MakeUppercase{\@uniname}

    \MakeUppercase{\@deptname}
    \vfill
    \includegraphics[scale=0.2]{graphics/hcmut_icon.png}
    \vfill
    {\Large\bfseries \@coursename\par}
    \vspace{0.8\baselineskip}
    \rule{0.85\linewidth}{0.5pt}\par
    \vspace{0.8\baselineskip}
    {\Large\bfseries \@reporttype\par}
    \vspace{0.6\baselineskip}
    \parbox{0.8\linewidth}{\centering\Huge\bfseries \@title\par}\par
    \vspace{0.8\baselineskip}
    \rule{0.85\linewidth}{0.9pt}\par
    \vfill
    \begin{tabular}{rll}
      Advisor: & \@advisor & \\
      Student: & \@stuname & \@stuid
    \end{tabular}
    \vfill
    \MakeUppercase{\@reportplace, \@reporttime}
  \end{center}
  \cleardoublepage
  \pagestyle{fancy}%
}
