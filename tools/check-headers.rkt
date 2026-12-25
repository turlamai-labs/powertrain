#!/usr/bin/env racket
#lang racket/base
;; tools/check-headers.rkt
;;
;; Checks that every C source and header under src/ and include/ follows the
;; comment standard in docs/coding-standard.md:
;;   - the file starts with a Doxygen-style block comment
;;   - the block carries @file, @module, @brief, @copyright, @author,
;;     @version and @misra; source files also carry @description
;;   - the @file entry names the file
;;   - the copyright and author lines use the standard wording
;;   - every static function is preceded by a block comment with @brief and
;;     one @param entry per parameter
;;   - the file contains only ASCII characters (comments are English)
;;
;; Usage: racket tools/check-headers.rkt [repository root]
;; The exit code is non-zero when any check fails.

(require racket/file
         racket/format
         racket/list
         racket/path
         racket/string)

(define expected-copyright "Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.")
(define expected-author "@author ren.ji")

(define (c-file? path)
  (regexp-match? #px"\\.(c|h)$" (path->string path)))

(define (file-header text)
  (define match (regexp-match #px"^/\\*\\*(.*?)\\*/" text))
  (and match (second match)))

(define (has-tag? header tag)
  (regexp-match? (pregexp (string-append "@" tag "(\\s|$)")) header))

;; Returns the problems of one file header.
(define (check-header path header)
  (define name (path->string (file-name-from-path path)))
  (define problems '())
  (for ([tag (in-list '("file" "module" "brief" "copyright" "author" "version" "misra"))])
    (unless (has-tag? header tag)
      (set! problems (cons (format "missing @~a" tag) problems))))
  (unless (string-contains? header (string-append "@file " name))
    (set! problems (cons (format "@file does not name ~a" name) problems)))
  (unless (string-contains? header expected-copyright)
    (set! problems (cons "copyright line differs from the standard wording" problems)))
  (unless (string-contains? header expected-author)
    (set! problems (cons "@author is not ren.ji" problems)))
  (if (and (string-suffix? (path->string path) ".c")
           (not (has-tag? header "description")))
      (cons "@description missing in a source file" problems)
      problems))

;; Returns the line numbers that contain a non-ASCII character.
(define (non-ascii-lines text)
  (for/list ([line (in-list (string-split text "\n"))]
             [n (in-naturals 1)]
             #:when (ormap (lambda (c) (> (char->integer c) 127)) (string->list line)))
    n))

;; A static function definition: its name, its parameter names and the text
;; of the documentation comment that precedes it, or "" when there is none.
(struct definition (name params comment) #:transparent)

;; Collects the static function definitions of a file by walking its lines.
;; A definition starts at a line whose first word is "static" and that is not a
;; variable declaration; it ends at the first line that opens the body with
;; "{".
(define (static-definitions lines)
  (define definitions '())
  (define comment "")
  (define in-comment #f)
  (define pending #f)
  (for ([line (in-list lines)])
    (define trimmed (string-trim line))
    (cond
      [in-comment
       (when (string-contains? trimmed "*/")
         (set! in-comment #f))
       (set! comment (string-append comment "\n" trimmed))]
      [(string-prefix? trimmed "/**")
       (set! comment trimmed)
       (unless (string-contains? trimmed "*/")
         (set! in-comment #t))]
      [else
       (define starts-signature?
         (and (string-prefix? trimmed "static ")
              (not pending)
              (string-contains? trimmed "(")
              (not (string-suffix? trimmed ";"))))
       ;; Any line outside a comment ends the reach of the previous comment,
       ;; unless it starts or continues a function signature.
       (unless (or pending starts-signature?) (set! comment ""))
       (cond
         [(and (string-prefix? trimmed "static ")
               (not pending)
               (string-contains? trimmed "(")
               (not (string-suffix? trimmed ";")))
          (set! pending trimmed)]
         [(and pending (not (string-suffix? trimmed ";")))
          (set! pending (string-append pending " " trimmed))])
       (when (and pending (string-contains? trimmed "{"))
         (define open (car (car (regexp-match-positions #rx"\\(" pending))))
         (define close (last (map car (regexp-match-positions #rx"\\)" pending))))
         (define before (string-trim (substring pending 0 open)))
         (define name (last (string-split before)))
         (define inside (string-trim (substring pending (add1 open) close)))
         (define params
           (if (string=? inside "")
               '()
               (map (lambda (p) (string-trim (last (string-split (string-trim p) " ")) #px"^\\*"))
                    (string-split inside ","))))
         (set! definitions (cons (definition name params comment) definitions))
         (set! pending #f))]))
  (reverse definitions))

(define (check-definition def)
  (define comment (definition-comment def))
  (define problems '())
  (unless (and (string-prefix? comment "/**") (string-contains? comment "@brief"))
    (set! problems (cons (format "static function ~a has no @brief comment" (definition-name def)) problems)))
  (for ([p (in-list (definition-params def))]
        #:unless (or (string=? p "void") (string-contains? comment (string-append " " p " "))))
    (set! problems (cons (format "static function ~a: no @param entry for ~a"
                                 (definition-name def) p) problems)))
  problems)

(define (check-file path)
  (define text (file->string path))
  (define header (file-header text))
  (define prefix (format "~a: " path))
  (if (not header)
      (list (string-append prefix "no file header block comment"))
      (map (lambda (p) (string-append prefix p))
           (append (check-header path header)
                   (map (lambda (n) (format "line ~a contains a non-ASCII character" n))
                        (non-ascii-lines text))
                   (append-map check-definition
                               (static-definitions (string-split text "\n")))))))

(define (c-files directory)
  (for/list ([path (in-directory directory)] #:when (c-file? path))
    path))

(define arguments (vector->list (current-command-line-arguments)))
(define root (if (null? arguments) (current-directory) (string->path (first arguments))))
(define files (append (c-files (build-path root "src"))
                      (c-files (build-path root "include"))))
(define problems (append-map check-file files))
(for ([problem (in-list problems)])
  (displayln problem))
(printf "~a files checked, ~a problems\n" (length files) (length problems))
(unless (null? problems) (exit 1))
