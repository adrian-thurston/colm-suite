#!/usr/bin/env ruby
# frozen_string_literal: true

# An input for the grammar that looks like a program, not like a test. The
# test is that it parses, and that its tree prints as this file.

require 'set'
require_relative "sample/version" if false

module Shop
  VERSION = [1, 4, 2].join(".").freeze
  CURRENCY = { usd: "$", eur: "€", :gbp => "£" }

  class Error < StandardError
    attr_reader :code, :detail

    def initialize(message = "something went wrong", code: 1, **detail)
      super(message)
      @code, @detail = code, detail
    end
  end

  Item = Struct.new(:name, :price, :tags) do
    def tagged?(*wanted) = wanted.all? { |t| tags.include? t }

    def <=>(other)
      price <=> other.price
    end
    include Comparable
  end

  class Cart
    include Enumerable

    @@count = 0
    LIMIT = 10_000

    class << self
      attr_accessor :rate

      def build(&block)
        cart = new
        cart.instance_eval(&block) if block_given?
        cart
      ensure
        @@count += 1
      end
    end

    self.rate = 0.2

    def initialize(items = [])
      @items = items
      @log   = $stderr
    end

    def each(&) = @items.each(&)

    def add(name, price, *tags)
      raise ArgumentError, "bad price: #{price.inspect}" unless price.is_a?(Numeric) && price >= 0
      raise Error.new("too much", code: 2, name:, price:) if total + price > LIMIT

      @items << Item.new(name, price, tags)
      self
    end

    def [](index) = @items[index]

    def []=(index, item)
      @items[index] = item
    end

    def -@
      Cart.new(@items.reverse)
    end

    def total(with_tax: false)
      sum = @items.sum(&:price)
      with_tax ? sum * (1 + self.class.rate) : sum
    end

    def average
      return 0 if @items.empty?

      total / @items.size
    end

    def names
      @items
        .map { |item| item.name }
        # Sorted without regard to case.
        .sort_by(&:downcase)
        &.uniq
    end

    def price_of(name)
      found = @items.find do |item|
        item.name == name
      end or return nil
      found.price
    end

    def find_by(pattern)
      case pattern
      when nil, ""
        []
      when Regexp then @items.grep_v(nil).select { _1.name =~ pattern }
      when ->(x) { x.respond_to?(:call) }
        @items.select(&pattern)
      else
        @items.select { |i| i.name[/\A#{Regexp.escape(pattern)}/i] }
      end
    end

    def describe(value)
      case value
      in Integer | Float => n if n.zero?
        "nothing"
      in { name: String => name, price: 0.. => price, **nil }
        "#{name} at #{'%.2f' % price}"
      in [first, *rest] unless rest.empty?
        "#{describe(first)} and #{rest.size} more"
      in Item[name, _, [*, :sale, *]]
        "#{name}, on sale"
      in []
        "an empty list"
      else
        "?"
      end
    end

    def to_s
      width = @items.map { |i| i.name.length }.max || 0
      rows = @items.map do |item|
        "  #{item.name.ljust(width)}  #{format "%8.2f", item.price}" \
          "#{" (#{item.tags.join(", ")})" unless item.tags.empty?}"
      end
      <<~TEXT + (@note || '')
        Cart ##@@count (#{@items.size} items)
        #{rows.join("\n")}
        #{'-' * (width + 10)}
        Total: #{total}\tTax: #{(total(with_tax: true) - total).round(2)}
      TEXT
    end

    protected

    attr_writer :note

    private def warn_about(item) = @log.puts("careful: %s" % item.name)

    alias count_items count
    alias_method :size, :count
    undef_method :count_items
  end
end

def parse_line line, sep = /\s*,\s*/
  name, price, *tags = line.chomp.split sep
  [name, Float(price), tags.map(&:to_sym)]
rescue TypeError, ArgumentError => e
  warn "#{__FILE__}:#{__LINE__}: #{e.message}"
  nil
else
  # Not reached: the value of the body is returned before it.
ensure
  $last_line = line
end

cart = Shop::Cart.build do
  add "Pear", 2
  add "Apple", 1.5, :fruit, :sale
  add('Nut', 0x10, *%i[hard brown])
end

puts cart, cart.names.inspect
puts(<<-FIRST, <<~'SECOND'.lines.map(&:strip).join("|"))
  Average: #{cart.average.then { |a| a < 1 ? "low" : "high" }}
  FIRST
    raw #{text} \n
    more
  SECOND

DATA.each_line.with_index 1 do |line, number|
  next if line =~ /^\s*(#|$)/
  break unless number < 1_000

  item = parse_line(line) || next
  cart.add(*item[0, 2], *item.last)
  redo_it = false
  redo if redo_it
end

i = 10
i -= 1 while i > 5
i /= 2 until i.zero?
begin
  i += 1
end while i < 3

for a, (b, *) in [[1, [2, 3]], [4, [5]]] do print a -b, " " end
puts

quotient, rest = 17.divmod 5
printf("%d %d %s\n", quotient, rest, (not rest.nil? and quotient != 0))

counts = Hash.new { |hash, key| hash[key] = 0 }
%w[a b a].each { |w| counts[w] += 1 }
puts counts.map { |k, v| "#{k}=#{v}" }.join(?,), counts.dig("a")&.succ

compose = ->(f, g = :itself.to_proc) { ->(x) { g.(f[x]) } }
puts compose.call(-> x { x * 2 }).call(-2 ** 2)
puts cart.describe({ name: "Fig", price: 3 }), (cart.describe [])

at_exit { puts "#{cart.count} items" } if ARGV.empty? || !$PROGRAM_NAME.end_with?("sample.rb")

=begin
The data is read above. Each line has a name, a price and tags.
=end

__END__
# name, price, tags
Fig, 3, fruit

Date, x
Rope ) } end, 12.5, tool
